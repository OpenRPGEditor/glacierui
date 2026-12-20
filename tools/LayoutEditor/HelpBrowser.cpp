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

#include <algorithm>
#include <cctype>
#include <sstream>

namespace glacier {
namespace {
std::string fold(std::string_view text) {
  std::string result(text);
  for (auto& c : result)
    if (c >= 'A' && c <= 'Z')
      c += 'a' - 'A';
  return result;
}

std::string anchor(std::string_view title) {
  auto result = fold(title);
  std::erase_if(result, [](unsigned char c) { return c < 128 && !std::isalnum(c) && c != ' ' && c != '-' && c != '_'; });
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
};

struct Run {
  Rect bounds;
  std::string text;
  int heading;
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
  PushButton* close = dialog.emplaceChild<PushButton>();
  TreeView* contents = dialog.emplaceChild<TreeView>();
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
  FontDescriptor fonts[3];
  std::uint64_t revision{};
  float wrapWidth{};
  float height{};
  bool jump = true;

  int current() const { return history[position]; }

  void filter() {
    const auto query = fold(search->text());
    clear->setEnabled(!query.empty());
    rows.clear();
    contents->clear();
    int selected = -1;
    for (int i = 0; i < int(sections.size()); ++i) {
      const auto& s = sections[i];
      if (!s.search.contains(query))
        continue;
      if (i == current())
        selected = int(rows.size());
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
    if (step)
      position += step;
    else if (index != current()) {
      history.resize(position + 1);
      history.push_back(index);
      ++position;
    }
    back->setEnabled(position > 0);
    forward->setEnabled(position + 1 < history.size());
    focusedLink = pressedLink = -1;
    jump = true;
    const auto row = std::ranges::find(rows, index);
    contents->setSelectedRow(row == rows.end() ? -1 : int(row - rows.begin()));
  }

  void follow(int index) {
    if (index < 0 || index >= int(links.size()))
      return;
    std::string_view target = links[index].target;
    const auto separator = target.find('#');
    auto page = target.substr(0, separator);
    if (page.empty())
      page = sections[current()].page;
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
    if (!body.contains(point))
      return -1;
    for (const auto& run : runs)
      if (run.link >= 0 && run.bounds.contains({point.x - body.x, point.y - body.y + scroll.value()}))
        return run.link;
    return -1;
  }

  void layout(Rect viewport) {
    dialog.layoutIn(viewport, {960, 650});
    const auto inner = dialog.contentsRect().inset(Margins::uniform(14));
    float h = util::max(30.f, search->sizeHint().height);
    float edge = inner.right();
    close->setGeometry({dialog.geometry().right() - 27, dialog.geometry().y + 2, 24, 24});
    for (auto* b : {forward, back, clear}) {
      const float width = util::min(inner.width * .18f, h);
      edge -= width;
      b->setGeometry({edge, inner.y, width, h});
      edge -= 8;
    }
    search->setGeometry({inner.x, inner.y, util::max(1.f, edge - inner.x), h});
    const auto below = inner.inset({0, h + 12, 0, 0});
    contents->setGeometry({below.x, below.y, below.width * .29f, below.height});
    body = below.inset({contents->geometry().width + 18, 0, 16, 0});
    scroll.setGeometry({body.right() + 2, body.y, 14, body.height});
    scroll.setPageStep(body.height);
  }
  void drawIcons(render::Renderer& renderer, const Palette& palette) const {
    for (auto* b : {back, forward, clear, close}) {
      if (!b->isVisible())
        continue;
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
      } else {
        line(-5, -5, 5, 5);
        line(-5, 5, 5, -5);
      }
    }
  }
  void typeset(render::Renderer& renderer);
};

HelpBrowser::HelpBrowser()
: m(std::make_unique<Impl>()) {
  m->dialog.setOpen(false);
  m->clear->clicked.connect([this] {
    m->search->setText({});
    m->clear->setFocused(false);
    m->search->setFocused(true);
  });
  m->back->clicked.connect([this] {
    if (m->position)
      m->navigate(m->history[m->position - 1], -1);
  });
  m->forward->clicked.connect([this] {
    if (m->position + 1 < m->history.size())
      m->navigate(m->history[m->position + 1], 1);
  });
  m->close->clicked.connect([this] { m->dialog.setOpen(false); });
  m->search->textChanged.connect([this](auto) { m->filter(); });
#include "HelpPages.inc"
}
HelpBrowser::~HelpBrowser() = default;

void HelpBrowser::addPage(std::string id, std::string markdown) {
  if (id.empty() || id.contains('#') || std::ranges::find(m->sections, id, &Section::page) != m->sections.end())
    return;
  std::istringstream input(std::move(markdown));
  bool first = true;
  for (std::string line; std::getline(input, line);) {
    if (line.ends_with('\r'))
      line.pop_back();
    if (line.empty())
      continue;
    const auto level = line.find_first_not_of('#');
    const bool heading = level >= 1 && level <= 6 && line.size() > level + 1 && line[level] == ' ';
    if (heading || first) {
      auto title = heading ? line.substr(level + 1) : id;
      m->sections.push_back({id, title, first ? "" : anchor(title), fold(title), {}});
      first = false;
      if (heading)
        continue;
    }
    auto& s = m->sections.back();
    s.search += ' ';
    auto visible = line;
    for (size_t link = 0; (link = visible.find("](", link)) != visible.npos;) {
      auto end = visible.find(')', link + 2);
      if (end == visible.npos)
        break;
      visible.erase(link + 1, end - link);
      ++link;
    }
    std::erase(visible, '`');
    s.search += fold(visible);
    s.lines.push_back(std::move(line));
  }
  if (isOpen())
    m->filter();
}

void HelpBrowser::open() {
  m->tips.cancel();
  m->dialog.setTitle(tr("Designer Help"));
  m->search->setPlaceholderText(tr("Search the manual"));
  m->clear->setToolTip(tr("Clear"));
  m->back->setToolTip(tr("Back"));
  m->forward->setToolTip(tr("Forward"));
  m->close->setToolTip(tr("Close"));
  m->search->setText({});
  m->filter();
  m->navigate(m->current());
  m->contents->setFocused(false);
  for (auto* button : {m->clear, m->back, m->forward, m->close}) {
    button->setFocused(false);
    button->setPressed(false);
    button->setHovered(false);
  }
  m->pointer = {-1, -1};
  m->scroll.setPressed(false);
  m->search->setFocused(true);
  m->dialog.setOpen(true);
}
bool HelpBrowser::isOpen() const { return m->dialog.isOpen(); }
std::string_view HelpBrowser::currentPage() const { return m->sections[m->current()].page; }
std::string_view HelpBrowser::currentSection() const { return m->sections[m->current()].key; }

// Keep the document in local coordinates so scrolling and dragging do not reshape text.
void HelpBrowser::Impl::typeset(render::Renderer& renderer) {
  auto& manager = FontManager::current();
  if (!runs.empty() && wrapWidth == body.width && revision == manager.metricsRevision())
    return;
  wrapWidth = body.width;
  revision = manager.metricsRevision();
  for (int i = 0; i < 3; i++) {
    fonts[i] = manager.defaultFont();
    if (i)
      fonts[i].weight = FontWeight::Bold;
    fonts[i].pointSize *= i == 1 ? 1.45f : i == 2 ? 1.14f : 1.f;
  }
  runs.clear();
  links.clear();
  height = 0;
  const auto space = renderer.measureText(" ").width;
  const float lineHeight = renderer.measureText("Ag").height + 6;
  for (auto& section : sections) {
    if (section.page != sections[current()].page)
      continue;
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
      auto append = [&](std::string_view text, bool code, int link) {
        while (!text.empty()) {
          const bool blank = text.front() == ' ';
          const auto word = text.substr(0, blank ? 1 : text.find(' '));
          const float w = blank ? space : renderer.measureText(word).width + (code ? 8 : 0);
          if (!blank && x > indent && x + w > wrapWidth) {
            x = indent;
            height += lineHeight;
          }
          // One underline and hit target per visual line, including spaces.
          if (link >= 0 && !runs.empty() && runs.back().link == link && runs.back().bounds.y == height) {
            runs.back().text += word;
            runs.back().bounds.width += w;
          } else if (!blank || link >= 0) {
            runs.push_back({{x, height, w, lineHeight}, std::string(word), 0, code, link});
          }
          x += w;
          text.remove_prefix(word.size());
        }
      };
      while (!line.empty()) {
        auto start = line.find_first_of("[`");
        append(line.substr(0, start), false, -1);
        if (start == line.npos)
          break;
        line.remove_prefix(start);
        const bool code = line.front() == '`';
        auto stop = line.find(code ? "`" : "](", 1);
        auto end = code || stop == line.npos ? stop : line.find(')', stop + 2);
        if (end == line.npos) {
          append(line.substr(0, 1), false, -1);
          line.remove_prefix(1);
          continue;
        }
        if (!code)
          links.push_back({std::string(line.substr(stop + 2, end - stop - 2)), height});
        append(line.substr(1, stop - 1), code, code ? -1 : int(links.size() - 1));
        line.remove_prefix(end + 1);
      }
      height += lineHeight + 6;
    }
    height += 12;
  }
}

void HelpBrowser::render(render::Renderer& renderer, const Theme& theme, Rect viewport) {
  if (!isOpen())
    return;
  auto& h = *m;
  h.layout(viewport);
  h.typeset(renderer);
  h.scroll.setRange(0, h.height - h.body.height);
  if (h.jump) {
    h.scroll.setValue(h.sections[h.current()].y);
    h.jump = false;
  }
  const auto& palette = theme.palette;
  renderer.drawRectFilled(viewport, Color::fromHex(0, .3f));
  h.dialog.render(renderer, theme);
  h.close->render(renderer, theme);
  h.drawIcons(renderer, palette);
  renderer.pushClipRect(h.body);
  int hovered = h.linkAt(h.pointer);
  for (const auto& run : h.runs) {
    auto box = run.bounds;
    box.x += h.body.x;
    box.y += h.body.y - h.scroll.value();
    if (box.bottom() < h.body.y)
      continue;
    if (box.y >= h.body.bottom())
      break;
    if (run.code)
      renderer.drawRectFilled(box, palette.surfaceActive, 3);
    auto color = run.heading == 2 && run.bounds.y == h.sections[h.current()].y ? palette.accent : palette.textPrimary;
    if (run.link >= 0) {
      const bool over = run.link == hovered;
      const bool pressed = over && run.link == h.pressedLink;
      if (pressed)
        renderer.drawRectFilled(box, palette.surfaceActive, 3);
      if (run.link == h.focusedLink)
        renderer.drawRect(box, {0, 0, 0, 0}, palette.focusBorder.value_or(palette.accent), 3);
      color = pressed ? palette.textPrimary : over ? palette.accentHover : palette.accent;
      if (over) {
        renderer.requestCursor(Cursor::Shape::Pointer);
        renderer.drawLine({box.x, box.bottom() - 4}, {box.right(), box.bottom() - 4}, color, pressed ? 2.f : 1.f);
      }
    }
    renderer.drawText({box.x + (run.code ? 4.f : 0.f), box.y}, run.text, color, h.fonts[run.heading]);
  }
  renderer.popClipRect();
  h.scroll.render(renderer, theme);
  h.tips.track(h.dialog);
  h.tips.render(renderer, theme, viewport);
}

void HelpBrowser::handle(const render::InputEvent& event, Rect viewport) {
  using enum render::InputEventType;
  if (!isOpen())
    return;
  auto& h = *m;
  h.tips.handleEvent(event);
  auto type = event.type;
  if (type == KeyEscape) {
    h.dialog.setOpen(false);
    return;
  }
  h.layout(viewport);
  if (!(type == MouseDown && h.close->geometry().contains({event.x, event.y})) && h.dialog.handleMove(event, viewport))
    return;
  FocusChain focus(h.dialog);
  const Vec2 point{event.x, event.y};
  auto buttons = {h.back, h.forward, h.clear, h.close};
  if (type == MouseMove || type == MouseLeave || type == FocusLost) {
    h.pointer = type == MouseMove ? point : Vec2{-1, -1};
    const bool release = type != MouseMove || event.leftButtonHeld == false;
    for (auto* b : buttons) {
      b->setHovered(b->geometry().contains(h.pointer));
      if (release)
        b->setPressed(false);
    }
    if (release) {
      h.scroll.setPressed(false);
      h.pressedLink = -1;
    }
    h.scroll.setHovered(h.scroll.geometry().contains(h.pointer));
    if (h.scroll.isPressed())
      h.scroll.setValueFromPoint(point);
    if (type == MouseMove)
      h.contents->handleEvent(event);
    else
      h.contents->clearHover();
    return;
  }
  if (type == MouseWheel) {
    if (h.contents->geometry().contains(h.pointer))
      h.contents->handleEvent(event);
    else
      h.scroll.setValue(h.scroll.value() - event.y * 60);
    return;
  }
  if (type == MouseDown && (event.button == 4 || event.button == 5)) {
    (event.button == 4 ? h.back : h.forward)->click();
    return;
  }
  if (type == MouseDown && event.button == 1) {
    h.focusedLink = -1;
    h.pointer = point;
    if (h.scroll.isVisible() && h.scroll.geometry().contains(point)) {
      h.scroll.setPressed(true);
      h.scroll.setValueFromPoint(point);
      return;
    }
    focus.handleEvent(event);
    for (auto* b : buttons)
      if (b->isEnabled() && b->geometry().contains(point))
        b->setPressed(true);
    if (h.contents->geometry().contains(point)) {
      const int row = h.contents->rowAt(point);
      h.contents->handleEvent(event);
      if (row >= 0 && row < int(h.rows.size()))
        h.navigate(h.rows[row]);
    }
    h.pressedLink = h.linkAt(point);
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
    if (h.pressedLink == h.linkAt(point))
      h.follow(h.pressedLink);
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
    if (!h.search->isFocused())
      return;
    std::string query(h.search->text());
    if (type == TextInput)
      query += event.text;
    else if (type == KeyDelete)
      query.clear();
    else if (!query.empty()) {
      auto pos = query.size() - 1;
      while (pos && (static_cast<unsigned char>(query[pos]) & 0xc0) == 0x80)
        --pos;
      query.resize(pos);
    }
    h.search->setText(std::move(query));
    return;
  }
  if (type == KeyDown || type == KeyUp || type == KeyHome || type == KeyEnd) {
    if ((h.search->isFocused() || h.contents->isFocused()) && h.focusedLink < 0) {
      const int last = int(h.rows.size()) - 1;
      if (last < 0)
        return;
      const int next = h.contents->selectedRow() + (type == KeyUp ? -1 : 1);
      const int row = type == KeyHome ? 0 : type == KeyEnd ? last : util::clamp(next, 0, last);
      h.contents->setSelectedRow(row);
      if (h.contents->isFocused())
        h.navigate(h.rows[row]);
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
      if (row >= 0 && row < int(h.rows.size()))
        h.navigate(h.rows[row]);
    } else
      focus.handleEvent(event);
  }
}
} // namespace glacier
