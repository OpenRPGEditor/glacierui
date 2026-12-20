#include "HelpBrowser.hpp"

#include "glacier/core/Font.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/display/ToolTip.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/ScrollBar.hpp"
#include "glacier/widgets/views/TreeView.hpp"

#include "glacier/widgets/input/ScriptEditor.hpp"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <map>
#include <sstream>

namespace glacier {
namespace {
std::string fold(std::string_view text) {
  std::string result(text);
  for (auto& c : result) {
    if (c >= 'A' && c <= 'Z') {
      c += 'a' - 'A';
    }
  }

  return result;
}

std::string anchor(std::string_view title) {
  auto result = fold(title);
  std::erase_if(result, [](unsigned char c) {
    return c < 128 && !std::isalnum(c) && c != ' ' && c != '-' && c != '_';
  });

  std::ranges::replace(result, ' ', '-');
  return result;
}

struct Section {
  std::string page;
  std::string title;
  std::string key;
  std::string search;
  std::vector<std::string> lines;
  float y{};
  size_t sourceLine{};
};

void parsePage(std::vector<Section>& sections, const std::string& id, std::string markdown) {
  std::istringstream input(std::move(markdown));
  bool first = true;
  size_t lineNumber = 0;
  for (std::string line; std::getline(input, line);) {
    ++lineNumber;
    if (line.ends_with('\r')) {
      line.pop_back();
    }

    if (line.empty()) {
      continue;
    }

    const auto level = line.find_first_not_of('#');
    const bool heading = level >= 1 && level <= 6 && line.size() > level + 1 && line[level] == ' ';
    if (heading || first) {
      auto title = heading ? line.substr(level + 1) : id;
      sections.push_back({id, title, first ? "" : anchor(title), fold(title), {}});
      sections.back().sourceLine = lineNumber - 1;
      first = false;
      if (heading) {
        continue;
      }
    }

    auto& s = sections.back();
    s.search += ' ';
    auto visible = line;
    for (size_t link = 0; (link = visible.find("](", link)) != visible.npos;) {
      auto end = visible.find(')', link + 2);
      if (end == visible.npos) {
        break;
      }

      visible.erase(link + 1, end - link);
      ++link;
    }

    std::erase(visible, '`');
    s.search += fold(visible);
    s.lines.push_back(std::move(line));
  }

  if (first) {
    sections.push_back({id, id, "", fold(id), {}});
  }
}

namespace fs = std::filesystem;

struct MarkdownFile {
  fs::path path;
  std::string source;

  bool writable() const {
    std::error_code ec;
    const auto info = fs::symlink_status(path, ec);
    constexpr auto write = fs::perms::owner_write | fs::perms::group_write | fs::perms::others_write;
    if (ec || !fs::is_regular_file(info) || (info.permissions() & write) == fs::perms::none) {
      return false;
    }

    const auto parent = fs::status(path.parent_path(), ec);
    return !ec && (parent.permissions() & write) != fs::perms::none && std::fstream(path, std::ios::binary | std::ios::in | std::ios::out).good();
  }

  bool save(std::string_view draft) {
    if (!writable()) {
      return false;
    }

    std::error_code ec;
    auto staging = path;
    staging += ".saving";
    if (!fs::create_directory(staging, ec)) {
      return false;
    }

    const auto temp = staging / "page.md";
    std::ofstream out(temp, std::ios::binary);
    out << draft;
    out.close();
    const auto original = fs::status(path, ec);
    if (!ec) {
      fs::permissions(temp, original.permissions(), ec);
    }

    bool ok = out && !ec && writable();
    if (ok) {
      std::ifstream in(path, std::ios::binary);
      const std::string current{std::istreambuf_iterator<char>(in), {}};
      ok = in.is_open() && !in.bad() && current == source;
    }

    if (ok) {
      fs::rename(temp, path, ec);
      ok = !ec;
    }

    fs::remove(temp, ec);
    fs::remove(staging, ec);
    if (ok) {
      source = draft;
    }

    return ok;
  }
};

struct Run {
  Rect bounds;
  std::string text;
  int font;
  bool code;
  int link;
};

struct Link {
  std::string target;
  float y;
};
} // namespace

struct HelpBrowser::Impl {
  Dialog dialog{""};
  LineEdit* search = dialog.emplaceChild<LineEdit>();
  PushButton* clear = dialog.emplaceChild<PushButton>();
  PushButton* back = dialog.emplaceChild<PushButton>();
  PushButton* forward = dialog.emplaceChild<PushButton>();
  TreeView* contents = dialog.emplaceChild<TreeView>();
  PushButton* outline = dialog.emplaceChild<PushButton>();
  PushButton* edit = dialog.emplaceChild<PushButton>();
  PushButton* save = dialog.emplaceChild<PushButton>();
  PushButton* cancel = dialog.emplaceChild<PushButton>();
  ScriptEditor* source = dialog.emplaceChild<ScriptEditor>();
  std::map<std::string, MarkdownFile> files;
  MarkdownFile* file = nullptr;
  bool wide = false;
  bool editing = false;
  bool preview = false;
  std::vector<Section> draft;
  ScrollBar scroll;
  ToolTip tips;
  Rect body{};
  Vec2 pointer{};
  std::vector<Section> sections;
  std::vector<int> rows;
  std::vector<int> history{0};
  size_t position{};
  std::vector<Run> runs;
  std::vector<Link> links;
  int focusedLink = -1;
  int pressedLink = -1;
  FontDescriptor fonts[5];
  std::uint64_t revision{};
  float wrapWidth{};
  float height{};
  bool jump = true;

  int current() const {
    return history[position];
  }

  void filter() {
    const auto query = fold(search->text());
    clear->setEnabled(!query.empty());
    rows.clear();
    contents->clear();
    int selected = -1;
    for (int i = 0; i < int(sections.size()); ++i) {
      const auto& s = sections[i];
      if (!s.search.contains(query)) {
        continue;
      }

      if (i == current()) {
        selected = int(rows.size());
      }

      rows.push_back(i);
      contents->addRootItem((s.key.empty() ? "" : "    ") + s.title);
    }

    contents->setHeaders({query.empty() ? tr("Contents") : rows.empty() ? tr("No matches") : tr("Search results")});
    contents->setSelectedRow(query.empty() ? selected : rows.empty() ? -1 : 0);
  }

  void navigate(int index, int step = 0) {
    if (sections[index].page != sections[current()].page) {
      runs.clear();
      links.clear();
    }

    if (step) {
      position += step;
    } else if (index != current()) {
      history.resize(position + 1);
      history.push_back(index);
      ++position;
    }

    back->setEnabled(position > 0);
    forward->setEnabled(position + 1 < history.size());
    focusedLink = pressedLink = -1;
    refreshFile();
    jump = true;
    const auto row = std::ranges::find(rows, index);
    contents->setSelectedRow(row == rows.end() ? -1 : int(row - rows.begin()));
  }

  void follow(int index) {
    if (index < 0 || index >= int(links.size())) {
      return;
    }

    std::string_view target = links[index].target;
    const auto separator = target.find('#');
    auto page = target.substr(0, separator);
    if (page.empty()) {
      page = sections[current()].page;
    }

    auto key = separator == target.npos ? std::string_view{} : target.substr(separator + 1);
    for (int i = 0; i < int(sections.size()); ++i) {
      if (sections[i].page == page && sections[i].key == key) {
        search->setText({});
        navigate(i);
        return;
      }
    }
  }

  int linkAt(Vec2 point) const {
    if (!body.contains(point)) {
      return -1;
    }

    for (const auto& run : runs) {
      if (run.link >= 0 && run.bounds.contains({point.x - body.x, point.y - body.y + scroll.value()})) {
        return run.link;
      }
    }

    return -1;
  }

  void refreshFile() {
    auto found = files.find(sections[current()].page);
    file = found == files.end() ? nullptr : &found->second;
    edit->setVisible(file && file->writable());
  }

  void syncOutline() {
    if (draft.empty()) {
      return;
    }

    int active = 0;
    while (active + 1 < int(draft.size()) && draft[active + 1].sourceLine <= source->cursorLine()) {
      ++active;
    }

    if (contents->selectedRow() != active) {
      contents->setSelectedRow(active);
      contents->scrollToRow(active);
    }
  }

  void updateOutline() {
    if (!editing) {
      return;
    }

    draft.clear();
    parsePage(draft, sections[current()].page, std::string(source->text()));
    contents->clear();
    contents->setHeaders({tr("Page outline")});
    for (const auto& section : draft) {
      contents->addRootItem((section.key.empty() ? "" : "    ") + section.title);
    }

    syncOutline();
  }

  void showSource(bool value) {
    preview = !value;
    edit->setText(value ? tr("Preview") : tr("Source"));
    source->setVisible(value);
    source->setFocused(value);
    jump = preview;
    runs.clear();
    links.clear();
    scroll.setValue(0);
  }

  void startEdit() {
    refreshFile();
    if (!edit->isVisible()) {
      return;
    }

    editing = true;
    dialog.setClosable(false);
    dialog.setTitle(trFormat("Editing {}", file->path.filename().string()));
    source->setText(file->source);
    source->goToLine(sections[current()].sourceLine);
    syncOutline();
    search->setFocused(false);
    contents->setFocused(false);
    showSource(true);
  }

  void finishEdit(bool commit) {
    if (commit) {
      if (!file->save(source->text())) {
        dialog.setTitle(tr("Could not save. Check file permissions and external changes."));
        return;
      }

      const auto id = sections[current()].page;
      std::vector<Section> updated;
      parsePage(updated, id, file->source);
      const auto first = std::ranges::find(sections, id, &Section::page);
      const auto offset = int(first - sections.begin());
      const auto count = int(std::ranges::count(sections, id, &Section::page));
      for (auto& index : history) {
        if (index >= offset + count) {
          index += int(updated.size()) - count;
        } else if (index >= offset) {
          const auto match = std::ranges::find(updated, sections[index].key, &Section::key);
          index = match == updated.end() ? offset : offset + int(match - updated.begin());
        }
      }

      sections.erase(first, first + count);
      sections.insert(sections.begin() + offset, updated.begin(), updated.end());
    }

    dialog.setTitle(tr("Designer Help"));
    dialog.setClosable(true);
    editing = preview = false;
    source->setFocused(false);
    search->setFocused(true);
    edit->setText(tr("Edit"));
    draft.clear();
    runs.clear();
    links.clear();
    filter();
    navigate(current());
  }

  void layout(Rect viewport) {
    dialog.layoutIn(viewport, {960, 650});
    const auto inner = dialog.contentsRect().inset(Margins::uniform(14));
    float h = util::max(30.f, search->sizeHint().height);
    float edge = inner.right();
    for (auto* b : {forward, back, clear}) {
      b->setVisible(!editing);
    }

    search->setVisible(!editing);

    const bool full = editing && wide && !preview;
    contents->setVisible(!full);
    outline->setVisible(editing && !preview);
    source->setVisible(editing && !preview);
    save->setVisible(editing);
    cancel->setVisible(editing);
    for (auto* b : {cancel, save, edit}) {
      if (!b->isVisible()) {
        continue;
      }

      const float width = util::min(inner.width * .29f, b->sizeHint().width);
      edge -= width;
      b->setGeometry({edge, inner.y, width, h});
      edge -= 8;
    }

    for (auto* b : {forward, back, clear}) {
      const float width = util::min(inner.width * .18f, h);
      edge -= width;
      b->setGeometry({edge, inner.y, width, h});
      edge -= 8;
    }

    const float outlineWidth = util::min(outline->sizeHint().width, util::max(0.f, edge - inner.x));
    outline->setGeometry({inner.x, inner.y, outlineWidth, h});
    search->setGeometry({inner.x, inner.y, util::max(1.f, edge - inner.x), h});
    const auto below = inner.inset({0, h + 12, 0, 0});
    contents->setGeometry({below.x, below.y, below.width * .29f, below.height});
    body = below.inset({contents->geometry().width + 18, 0, 16, 0});
    source->setGeometry(full ? below : body);
    scroll.setGeometry({body.right() + 2, body.y, 14, body.height});
    scroll.setPageStep(body.height);
  }

  void drawIcons(render::Renderer& renderer, const Palette& palette) const {
    for (auto* b : {back, forward, clear}) {
      if (!b->isVisible()) {
        continue;
      }

      const auto rect = b->geometry();
      const Vec2 center{rect.x + rect.width * .5f, rect.y + rect.height * .5f};
      const float scale = util::min(rect.width, rect.height) / 30.f;
      const auto ink = b->isEnabled() ? palette.buttonText.value_or(palette.textPrimary) : palette.textDisabled;
      auto line = [&](float x, float y, float endX, float endY) {
        renderer.drawLine({center.x + x * scale, center.y + y * scale}, {center.x + endX * scale, center.y + endY * scale}, ink, 1.8f * scale);
      };

      if (b == back || b == forward) {
        const float d = b == back ? 1.f : -1.f;
        line(-7 * d, 0, 7 * d, 0);
        line(-7 * d, 0, -1 * d, -6);
        line(-7 * d, 0, -1 * d, 6);
      } else if (b == clear) {
        line(-9, 0, -4, -6);
        line(-4, -6, 8, -6);
        line(8, -6, 8, 6);
        line(8, 6, -4, 6);
        line(-4, 6, -9, 0);
        line(-1, -3, 5, 3);
        line(-1, 3, 5, -3);
      }
    }
  }

  void typeset(render::Renderer& renderer);
};

HelpBrowser::HelpBrowser()
: m(std::make_unique<Impl>()) {
  m->dialog.setOpen(false);
  m->source->setLanguage({.name = "Markdown", .markdown = true});
  m->source->textChanged.connect([this](auto) {
    m->updateOutline();
  });

  m->outline->setText(tr("Hide outline"));
  m->outline->clicked.connect([this] {
    m->wide = !m->wide;
    m->outline->setText(m->wide ? tr("Show outline") : tr("Hide outline"));
    m->source->setFocused(true);
  });

  m->edit->clicked.connect([this] {
    if (m->editing) {
      m->showSource(m->preview);
    } else {
      m->startEdit();
    }
  });

  m->cancel->clicked.connect([this] {
    m->finishEdit(false);
  });

  m->save->clicked.connect([this] {
    m->finishEdit(true);
  });

  m->clear->clicked.connect([this] {
    m->search->setText({});
    m->clear->setFocused(false);
    m->search->setFocused(true);
  });

  m->back->clicked.connect([this] {
    if (m->position) {
      m->navigate(m->history[m->position - 1], -1);
    }
  });

  m->forward->clicked.connect([this] {
    if (m->position + 1 < m->history.size()) {
      m->navigate(m->history[m->position + 1], 1);
    }
  });

  m->search->textChanged.connect([this](auto) {
    m->filter();
  });
#include "HelpPages.inc"
}

HelpBrowser::~HelpBrowser() = default;

void HelpBrowser::addPage(std::string id, std::string markdown) {
  if (id.empty() || id.contains('#') || std::ranges::find(m->sections, id, &Section::page) != m->sections.end()) {
    return;
  }

  parsePage(m->sections, id, std::move(markdown));
  if (isOpen()) {
    m->filter();
  }
}

bool HelpBrowser::addFile(std::string id, const fs::path& path) {
  std::error_code ec;
  const auto absolute = fs::absolute(path, ec);
  if (ec || !fs::is_regular_file(absolute, ec) || id.empty() || id.contains('#') || std::ranges::find(m->sections, id, &Section::page) != m->sections.end()) {
    return false;
  }

  std::ifstream input(absolute, std::ios::binary);
  if (!input) {
    return false;
  }

  std::string text{std::istreambuf_iterator<char>(input), {}};
  if (input.bad() || text.contains(char(0))) {
    return false;
  }

  addPage(id, text);
  m->files.emplace(id, MarkdownFile{absolute, std::move(text)});
  return true;
}

bool HelpBrowser::editing() const {
  return m->editing;
}

bool HelpBrowser::canEdit() const {
  return m->file && m->file->writable();
}

void HelpBrowser::open() {
  if (m->editing) {
    return;
  }

  m->edit->setText(tr("Edit"));
  m->save->setText(tr("Save"));
  m->cancel->setText(tr("Cancel"));
  m->tips.cancel();
  m->dialog.setTitle(tr("Designer Help"));
  m->search->setPlaceholderText(tr("Search the manual"));
  m->clear->setToolTip(tr("Clear"));
  m->back->setToolTip(tr("Back"));
  m->forward->setToolTip(tr("Forward"));
  m->search->setText({});
  m->filter();
  m->navigate(m->current());
  m->contents->setFocused(false);
  for (auto* button : {m->clear, m->back, m->forward}) {
    button->setFocused(false);
    button->setPressed(false);
    button->setHovered(false);
  }

  m->pointer = {-1, -1};
  m->scroll.setPressed(false);
  m->search->setFocused(true);
  m->dialog.setOpen(true);
}

bool HelpBrowser::isOpen() const {
  return m->dialog.isOpen();
}

std::string_view HelpBrowser::currentPage() const {
  return m->sections[m->current()].page;
}

std::string_view HelpBrowser::currentSection() const {
  return m->sections[m->current()].key;
}

// Keep the document in local coordinates so scrolling and dragging do not reshape text.
void HelpBrowser::Impl::typeset(render::Renderer& renderer) {
  auto& manager = FontManager::current();
  if (!runs.empty() && wrapWidth == body.width && revision == manager.metricsRevision()) {
    return;
  }

  wrapWidth = body.width;
  revision = manager.metricsRevision();
  for (int i = 0; i < 5; i++) {
    fonts[i] = manager.defaultFont();
    if (i == 4) {
      fonts[i].italic = true;
    } else if (i) {
      fonts[i].weight = FontWeight::Bold;
    }

    fonts[i].pointSize *= i == 1 ? 1.45f : i == 2 ? 1.14f : 1.f;
  }

  runs.clear();
  links.clear();
  height = 0;
  const auto space = renderer.measureText(" ").width;
  const float lineHeight = renderer.measureText("Ag").height + 6;
  for (auto& section : preview ? draft : sections) {
    if (section.page != sections[current()].page) {
      continue;
    }

    section.y = height;
    const int level = section.key.empty() ? 1 : 2;
    const auto size = renderer.measureText(section.title, fonts[level]);
    runs.push_back({{0, height, size.width, size.height}, section.title, level, false, -1});
    height += size.height + 8;
    for (std::string_view line : section.lines) {
      const bool bullet = line.starts_with("- ") || line.starts_with("* ");
      const float indent = bullet ? 20.f : 0.f;
      if (bullet) {
        runs.push_back({{2, height, 16, lineHeight}, "•", 0, false, -1});
        line.remove_prefix(2);
      }

      float x = indent;
      auto append = [&](std::string_view text, bool code, int link, int font = 0) {
        while (!text.empty()) {
          const bool blank = text.front() == ' ';
          const auto word = text.substr(0, blank ? 1 : text.find(' '));
          const float w = blank ? space : renderer.measureText(word, fonts[font]).width + (code ? 8 : 0);
          if (!blank && x > indent && x + w > wrapWidth) {
            x = indent;
            height += lineHeight;
          }

          // One underline and hit target per visual line, including spaces.
          if (link >= 0 && !runs.empty() && runs.back().link == link && runs.back().bounds.y == height) {
            runs.back().text += word;
            runs.back().bounds.width += w;
          } else if (!blank || link >= 0) {
            runs.push_back({{x, height, w, lineHeight}, std::string(word), font, code, link});
          }

          x += w;
          text.remove_prefix(word.size());
        }
      };

      while (!line.empty()) {
        auto start = line.find_first_of("[`*_");
        append(line.substr(0, start), false, -1);
        if (start == line.npos) {
          break;
        }

        line.remove_prefix(start);
        if (line.front() == '*' || line.front() == '_') {
          const auto marker = line.substr(0, line.starts_with("**") || line.starts_with("__") ? 2 : 1);
          const auto stop = line.find(marker, marker.size());
          if (stop != line.npos && stop > marker.size() && line[marker.size()] != ' ' && line[stop - 1] != ' ') {
            append(line.substr(marker.size(), stop - marker.size()), false, -1, marker.size() == 2 ? 3 : 4);
            line.remove_prefix(stop + marker.size());
          } else {
            append(marker, false, -1);
            line.remove_prefix(marker.size());
          }

          continue;
        }

        const bool code = line.front() == '`';
        auto stop = line.find(code ? "`" : "](", 1);
        auto end = code || stop == line.npos ? stop : line.find(')', stop + 2);
        if (end == line.npos) {
          append(line.substr(0, 1), false, -1);
          line.remove_prefix(1);
          continue;
        }

        if (!code) {
          links.push_back({std::string(line.substr(stop + 2, end - stop - 2)), height});
        }

        append(line.substr(1, stop - 1), code, code ? -1 : int(links.size() - 1));
        line.remove_prefix(end + 1);
      }

      height += lineHeight + 6;
    }

    height += 12;
  }
}

void HelpBrowser::render(render::Renderer& renderer, const Theme& theme, Rect viewport) {
  if (!isOpen()) {
    return;
  }

  auto& h = *m;
  h.layout(viewport);
  if (h.editing && !h.preview) {
    renderer.drawRectFilled(viewport, Color::fromHex(0, .3f));
    h.dialog.render(renderer, theme);
    return;
  }

  h.typeset(renderer);
  h.scroll.setRange(0, h.height - h.body.height);
  if (h.jump) {
    h.scroll.setValue(h.preview && h.contents->selectedRow() >= 0 ? h.draft[h.contents->selectedRow()].y : h.sections[h.current()].y);
    h.jump = false;
  }

  const auto& palette = theme.palette;
  renderer.drawRectFilled(viewport, Color::fromHex(0, .3f));
  h.dialog.render(renderer, theme);
  h.drawIcons(renderer, palette);
  renderer.pushClipRect(h.body);
  int hovered = h.preview ? -1 : h.linkAt(h.pointer);
  for (const auto& run : h.runs) {
    auto box = run.bounds;
    box.x += h.body.x;
    box.y += h.body.y - h.scroll.value();
    if (box.bottom() < h.body.y) {
      continue;
    }

    if (box.y >= h.body.bottom()) {
      break;
    }

    if (run.code) {
      renderer.drawRectFilled(box, palette.surfaceActive, 3);
    }

    auto color =
        run.font == 2 && run.bounds.y == (h.preview && h.contents->selectedRow() >= 0 ? h.draft[h.contents->selectedRow()].y : h.sections[h.current()].y) ? palette.accent : palette.textPrimary;
    if (run.link >= 0) {
      const bool over = run.link == hovered;
      const bool pressed = over && run.link == h.pressedLink;
      if (pressed) {
        renderer.drawRectFilled(box, palette.surfaceActive, 3);
      }

      if (run.link == h.focusedLink) {
        renderer.drawRect(box, {0, 0, 0, 0}, palette.focusBorder.value_or(palette.accent), 3);
      }

      color = pressed ? palette.textPrimary : over ? palette.accentHover : palette.accent;
      if (over) {
        renderer.requestCursor(Cursor::Shape::Pointer);
        renderer.drawLine({box.x, box.bottom() - 4}, {box.right(), box.bottom() - 4}, color, pressed ? 2.f : 1.f);
      }
    }

    renderer.drawText({box.x + (run.code ? 4.f : 0.f), box.y}, run.text, color, h.fonts[run.font]);
  }

  renderer.popClipRect();
  h.scroll.render(renderer, theme);
  h.tips.track(h.dialog);
  h.tips.render(renderer, theme, viewport);
}

void HelpBrowser::handle(const render::InputEvent& event, Rect viewport) {
  using enum render::InputEventType;
  if (!isOpen()) {
    return;
  }

  auto& h = *m;
  h.tips.handleEvent(event);
  auto type = event.type;
  if (h.editing && type == KeySave) {
    h.finishEdit(true);
    return;
  }

  if (h.editing && type == KeyEscape) {
    if (h.preview) {
      h.showSource(true);
    } else if (h.source->text() == h.file->source) {
      h.finishEdit(false);
    } else {
      h.dialog.setTitle(tr("Unsaved changes. Choose Save or Cancel."));
    }

    return;
  }

  if (type == KeyEscape) {
    h.dialog.setOpen(false);
    return;
  }

  h.layout(viewport);
  if (h.dialog.handleMove(event, viewport)) {
    return;
  }

  FocusChain focus(h.dialog);
  const Vec2 point{event.x, event.y};
  auto buttons = {h.back, h.forward, h.clear, h.edit, h.save, h.cancel, h.outline};
  if (h.editing) {
    if (type == MouseMove) {
      h.source->setHovered(h.source->geometry().contains(point));
    }

    if (h.contents->handleScrollBarEvent(event)) {
      return;
    }

    if (h.contents->isVisible() && type == MouseDown && event.button == 1 && h.contents->geometry().contains(point)) {
      const int row = h.contents->rowAt(point);
      if (row >= 0 && row < int(h.draft.size())) {
        h.contents->setSelectedRow(row);
        h.source->goToLine(h.draft[row].sourceLine);
        if (h.preview) {
          h.scroll.setValue(h.draft[row].y);
        } else {
          h.source->setFocused(true);
        }
      }

      return;
    }

    if (h.contents->isVisible() && type == MouseWheel && h.contents->geometry().contains(h.pointer)) {
      h.contents->handleEvent(event);
      return;
    }
  }

  if (h.editing && !h.preview && (type != MouseDown || h.source->geometry().contains(point)) && h.source->handleEvent(event)) {
    h.syncOutline();
    return;
  }

  if (h.editing && type != MouseMove && type != MouseDown && type != MouseUp && type != FocusLost && type != MouseLeave && type != MouseWheel) {
    return;
  }

  if (type == MouseMove || type == MouseLeave || type == FocusLost) {
    h.pointer = type == MouseMove ? point : Vec2{-1, -1};
    const bool release = type != MouseMove || event.leftButtonHeld == false;
    for (auto* b : buttons) {
      b->setHovered(b->isVisible() && b->geometry().contains(h.pointer));
      if (release) {
        b->setPressed(false);
      }
    }

    if (release) {
      h.scroll.setPressed(false);
      h.pressedLink = -1;
    }

    h.scroll.setHovered(h.scroll.geometry().contains(h.pointer));
    if (h.scroll.isPressed()) {
      h.scroll.setValueFromPoint(point);
    }

    if (type == MouseMove) {
      h.contents->handleEvent(event);
    } else {
      h.contents->clearHover();
    }

    return;
  }

  if (type == MouseWheel) {
    if (!h.editing && h.contents->geometry().contains(h.pointer)) {
      h.contents->handleEvent(event);
    } else {
      h.scroll.setValue(h.scroll.value() - event.y * 60);
    }

    return;
  }

  if (!h.editing && type == MouseDown && (event.button == 4 || event.button == 5)) {
    (event.button == 4 ? h.back : h.forward)->click();
    return;
  }

  if (type == MouseDown && event.button == 1) {
    h.focusedLink = -1;
    h.pointer = point;
    if ((!h.editing || h.preview) && h.scroll.isVisible() && h.scroll.geometry().contains(point)) {
      h.scroll.setPressed(true);
      h.scroll.setValueFromPoint(point);
      return;
    }

    if (!h.editing) {
      focus.handleEvent(event);
    }

    for (auto* b : buttons) {
      if (b->isVisible() && b->isEnabled() && b->geometry().contains(point)) {
        b->setPressed(true);
      }
    }

    if (!h.editing && h.contents->geometry().contains(point)) {
      const int row = h.contents->rowAt(point);
      h.contents->handleEvent(event);
      if (row >= 0 && row < int(h.rows.size())) {
        h.navigate(h.rows[row]);
      }
    }

    h.pressedLink = h.editing ? -1 : h.linkAt(point);
    return;
  }

  if (type == MouseUp && event.button == 1) {
    h.pointer = point;
    h.contents->handleEvent(event);
    h.scroll.setPressed(false);
    for (auto* b : buttons) {
      const bool activate = b->isPressed() && b->geometry().contains(point);
      b->setPressed(false);
      if (activate) {
        b->click();
        return;
      }
    }

    if (!h.editing && h.pressedLink == h.linkAt(point)) {
      h.follow(h.pressedLink);
    }

    h.pressedLink = -1;
    return;
  }

  if (type == KeyTab) {
    if (h.contents->isFocused()) {
      h.focusedLink += event.shift ? -1 : 1;
      if (h.focusedLink >= 0 && h.focusedLink < int(h.links.size())) {
        h.scroll.setValue(h.links[h.focusedLink].y - h.body.height / 2);
        return;
      }
    }

    h.focusedLink = -1;
    focus.handleEvent(event);
    return;
  }

  if (type == KeyLeft || type == KeyRight) {
    (type == KeyLeft ? h.back : h.forward)->click();
    return;
  }

  if (type == TextInput || type == KeyBackspace || type == KeyDelete) {
    if (!h.search->isFocused()) {
      return;
    }

    std::string query(h.search->text());
    if (type == TextInput) {
      query += event.text;
    } else if (type == KeyDelete) {
      query.clear();
    } else if (!query.empty()) {
      auto pos = query.size() - 1;
      while (pos && (static_cast<unsigned char>(query[pos]) & 0xc0) == 0x80) {
        --pos;
      }

      query.resize(pos);
    }

    h.search->setText(std::move(query));
    return;
  }

  if (type == KeyDown || type == KeyUp || type == KeyHome || type == KeyEnd) {
    if ((h.search->isFocused() || h.contents->isFocused()) && h.focusedLink < 0) {
      const int last = int(h.rows.size()) - 1;
      if (last < 0) {
        return;
      }

      const int next = h.contents->selectedRow() + (type == KeyUp ? -1 : 1);
      const int row = type == KeyHome ? 0 : type == KeyEnd ? last : util::clamp(next, 0, last);
      h.contents->setSelectedRow(row);
      if (h.contents->isFocused()) {
        h.navigate(h.rows[row]);
      }
    } else {
      const float next = h.scroll.value() + (type == KeyUp ? -40 : 40);
      h.scroll.setValue(type == KeyHome ? 0 : type == KeyEnd ? h.scroll.maximum() : next);
    }

    return;
  }

  if (type == KeyEnter || type == KeySpace) {
    if (h.focusedLink >= 0) {
      h.follow(h.focusedLink);
      return;
    }

    if (type == KeyEnter && (h.search->isFocused() || h.contents->isFocused())) {
      int row = h.contents->selectedRow();
      if (row >= 0 && row < int(h.rows.size())) {
        h.navigate(h.rows[row]);
      }
    } else {
      focus.handleEvent(event);
    }
  }
}
} // namespace glacier
