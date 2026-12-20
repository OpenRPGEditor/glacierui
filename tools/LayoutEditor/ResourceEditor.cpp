#include "ResourceEditor.hpp"

#include "glacier/core/Translation.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/input/LineEdit.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <fstream>
#include <ranges>
#include <set>

namespace glacier {
namespace {
namespace fs = std::filesystem;
using Json = nlohmann::ordered_json;

enum class Embed {
  Drop,
  Dev,
  Always
};

Embed mode(const Json& node) {
  if (!node.contains("embed")) {
    return Embed::Always;
  }

  const auto& value = node["embed"];
  if (value == false || value == "drop") {
    return Embed::Drop;
  }

  return value == "dev" ? Embed::Dev : Embed::Always;
}

std::string modeName(Embed value) {
  if (value == Embed::Drop) {
    return tr("Drop");
  }

  if (value == Embed::Dev) {
    return tr("Dev");
  }

  return tr("Embed");
}

bool validEntry(const Json& node, int depth) {
  if (node.is_string()) {
    return depth && !node.get_ref<const std::string&>().empty();
  }

  if (!node.is_object() || depth > 64 || (node.contains("embed") && !node["embed"].is_boolean() && node["embed"] != "embed" && node["embed"] != "drop" && node["embed"] != "dev")) {
    return false;
  }

  for (auto key : {"path", "alias", "prefix"}) {
    if (node.contains(key) && !node[key].is_string()) {
      return false;
    }
  }

  if (!node.contains("files")) {
    return depth && !node.value("path", "").empty();
  }

  return node["files"].is_array() && std::ranges::all_of(node["files"], [depth](const auto& child) {
           return validEntry(child, depth + 1);
         });
}

std::string pathOf(const Json& node) {
  return node.is_string() ? node.get<std::string>() : node.value("path", "");
}

std::string nameOf(const Json& node) {
  if (node.is_string()) {
    return pathOf(node);
  }

  if (node.contains("files") && node.contains("prefix")) {
    return node["prefix"].get<std::string>();
  }

  return node.value("alias", pathOf(node));
}

bool validNames(const Json& node, std::string prefix, std::set<std::string>& paths, bool root = true) {
  if (!root && mode(node) == Embed::Drop) {
    return true;
  }

  auto name = root ? node.value("prefix", "") : nameOf(node);
  if (root && name.starts_with('/')) {
    name.erase(0, 1);
  }

  if (root && name.ends_with('/')) {
    name.pop_back();
  }

  if (!name.empty()) {
    if (name.starts_with('/') || name.ends_with('/') || name.contains("//") || name.find_first_of("\\:") != std::string::npos || std::ranges::any_of(name, [](unsigned char c) {
          return c < 32;
        })) {
      return false;
    }

    for (const auto& part : fs::path(name)) {
      if (part == "." || part == "..") {
        return false;
      }
    }

    prefix += name;
  }

  if (!node.contains("files")) {
    return !name.empty() && paths.insert(prefix).second;
  }

  if (!name.empty()) {
    prefix += '/';
  }

  for (const auto& child : node["files"]) {
    if (!validNames(child, prefix, paths, false)) {
      return false;
    }
  }

  return true;
}
} // namespace

ResourceEditor::ResourceEditor(render::RenderWindow& window)
: m_window(window)
, m_new(tr("New"))
, m_open(tr("Open"))
, m_save(tr("Save"))
, m_add(tr("Add file"))
, m_group(tr("Add group"))
, m_remove(tr("Remove")) {
  m_tools.setMovable(false);
  for (auto* action : {&m_new, &m_open, &m_save, &m_add, &m_group, &m_remove}) {
    m_tools.addAction(action);
  }

  m_new.triggered.connect([this](bool) {
    choose(Request::New);
  });

  m_open.triggered.connect([this](bool) {
    choose(Request::Open);
  });

  m_save.triggered.connect([this](bool) {
    save();
  });

  m_add.triggered.connect([this](bool) {
    choose(Request::Add);
  });

  m_group.triggered.connect([this](bool) {
    addGroup();
  });

  m_remove.triggered.connect([this](bool) {
    remove();
  });

  m_dialog.accepted.connect([this] {
    auto path = m_dialog.selectedPath();
    if (m_request == Request::Add) {
      addFile(path);
      return;
    }

    if (m_request == Request::New && path.extension().empty()) {
      path += ".grc";
    }

    std::error_code ec;
    if (m_request == Request::New && fs::exists(path, ec)) {
      m_message = tr("Choose a new manifest name");
      return;
    }

    open(path);
  });

  m_tree.setHeaders({tr("Resource"), tr("Source"), tr("Embed")});
  m_tree.setColumnsResizable(true);
  m_tree.setColumnWidth(2, 126);
  m_tree.setColumnAlignment(2, Alignment::Center);
  m_tree.selectionChanged.connect([this](int row) {
    inspect(row);
  });

  m_tree.expansionChanged.connect([this](int row, bool) {
    const auto index = m_rows[row];
    rebuild(index);
  });

  DiagnosticBag diagnostics;
  if (!m_form.load(R"([
    {"type":"Label","id":"caption"},
    {"type":"LineEdit","id":"alias","translatable":true,"toolTip":"Set the name used to look up this resource."},
    {"type":"CheckBox","id":"embed","tristate":true,"translatable":true,"toolTip":"Dev includes this entry in Debug builds only.\nDrop excludes it from all builds.\nEmbed includes it whenever its parent is included."}
  ])",
                   diagnostics)) {
    m_message = diagnostics.lastError();
  }

  m_form.action.connect([this](const auto& e) {
    edit(e);
  });

  m_root = {{"files", Json::array()}};
  rebuild({});
}

void ResourceEditor::choose(Request request) {
  if (request != Request::Add && m_dirty && !m_confirmDiscard) {
    m_confirmDiscard = true;
    m_message = tr("Choose New or Open again to discard your edits");
    return;
  }

  m_confirmDiscard = false;
  m_request = request;
  FileDialog::Options options;
  options.directory = m_file.parent_path();
  if (request == Request::Add) {
    options.title = tr("Add resource");
    if (!group().empty()) {
      options.directory = source(group());
    }
  } else {
    options.title = request == Request::New ? tr("New resource manifest") : tr("Open resource manifest");
    options.filters = {{tr("Glacier resources"), "*.grc"}};
    if (request == Request::New) {
      options.mode = FileDialog::Mode::SaveFile;
      options.fileName = "resources.grc";
    }
  }

  m_dialog.open(std::move(options), &m_window);
}

bool ResourceEditor::open(const fs::path& file) {
  std::error_code ec;
  const auto path = fs::absolute(file, ec);
  if (ec || path.extension() != ".grc") {
    m_message = tr("Choose a .grc manifest");
    return false;
  }

  const bool exists = fs::exists(path, ec);
  Json root = {{"files", Json::array()}};
  if (exists || ec) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
      m_message = tr("Could not read the resource manifest");
      return false;
    }

    input.seekg(0, std::ios::end);
    if (!input || input.tellg() > std::streamoff(16 * 1024 * 1024)) {
      m_message = tr("Manifest exceeds 16 MiB");
      return false;
    }

    input.seekg(0);
    root = Json::parse(input, nullptr, false);
    if (input.bad() || !validEntry(root, 0)) {
      m_message = tr("Invalid resource manifest");
      return false;
    }
  }

  m_root = std::move(root);
  m_file = path;
  m_dirty = !exists;
  m_confirmDiscard = false;
  m_message = exists ? "" : tr("New manifest");
  m_tree.clear();
  rebuild({});
  return true;
}

bool ResourceEditor::save() {
  std::set<std::string> paths;
  if (m_file.empty() || !validEntry(m_root, 0) || !validNames(m_root, {}, paths)) {
    m_message = tr("Check for duplicate or invalid resource names");
    return false;
  }

  auto contents = m_root.dump(2);
  contents += '\n';
  if (contents.size() > 16 * 1024 * 1024) {
    m_message = tr("Manifest exceeds 16 MiB");
    return false;
  }

  auto temp = m_file;
  temp += ".tmp-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
  std::ofstream output(temp, std::ios::binary | std::ios::noreplace);
  if (!output) {
    m_message = tr("Could not stage the resource manifest");
    return false;
  }

  output << contents;
  output.close();
  std::error_code ec;
  if (output) {
    fs::rename(temp, m_file, ec);
  }

  if (!output || ec) {
    fs::remove(temp, ec);
    m_message = tr("Could not save the resource manifest");
    return false;
  }

  m_dirty = m_confirmDiscard = false;
  m_message = tr("Saved");
  return true;
}

ResourceEditor::Json& ResourceEditor::entry(const Index& index) {
  auto* node = &m_root;
  for (auto i : index) {
    node = &(*node)["files"][i];
  }

  return *node;
}

fs::path ResourceEditor::source(const Index& index) const {
  auto path = m_file.parent_path();
  const auto* node = &m_root;
  for (auto i : index) {
    node = &(*node)["files"][i];
    path /= pathOf(*node);
  }

  return path.lexically_normal();
}

ResourceEditor::Index ResourceEditor::group() const {
  auto index = m_selected;
  const auto* node = &m_root;
  for (auto i : index) {
    node = &(*node)["files"][i];
  }

  if (!node->contains("files")) {
    index.pop_back();
  }

  return index;
}

void ResourceEditor::changed() {
  m_dirty = true;
  m_confirmDiscard = false;
  m_message = tr("Unsaved changes");
}

bool ResourceEditor::addFile(const fs::path& path) {
  if (m_file.empty()) {
    return false;
  }

  std::error_code ec;
  auto index = group();
  const auto relative = fs::relative(path, source(index), ec);
  if (ec || relative.empty() || !fs::is_regular_file(path, ec)) {
    m_message = tr("Choose a file on the manifest drive");
    return false;
  }

  auto& files = entry(index)["files"];
  files.push_back({{"path", relative.generic_string()}, {"alias", path.filename().string()}});
  index.push_back(files.size() - 1);
  changed();
  rebuild(index);
  return true;
}

void ResourceEditor::addGroup() {
  if (m_file.empty()) {
    return;
  }

  auto index = group();
  auto& files = entry(index)["files"];
  files.push_back({{"prefix", "group" + std::to_string(files.size() + 1)}, {"files", Json::array()}});
  index.push_back(files.size() - 1);
  changed();
  rebuild(index);
}

void ResourceEditor::remove() {
  if (m_selected.empty()) {
    return;
  }

  auto index = m_selected;
  const auto child = index.back();
  index.pop_back();
  entry(index)["files"].erase(child);
  changed();
  rebuild(index);
}

void ResourceEditor::rebuild(const Index& selection) {
  // TreeView reports visible row numbers. Keep manifest indices independent of expansion.
  std::vector<Index> rows;
  int selected = 0;
  const auto fill = [&](auto&& visit, TreeNode& item, const Json& node, Index index, bool visible, Embed inherited) -> void {
    if (visible) {
      if (index == selection) {
        selected = int(rows.size());
      }

      rows.push_back(index);
    }

    const bool group = node.contains("files");
    const auto own = index.empty() ? Embed::Always : mode(node);
    const auto effective = util::min(own, inherited);
    const auto name = index.empty() ? node.value("prefix", "") : nameOf(node);
    item.label = index.empty() ? ":/" + (name.starts_with('/') ? name.substr(1) : name) : name.empty() ? tr("(unnamed)") : name;
    item.columns = {index.empty() ? m_file.filename().string() : pathOf(node), index.empty() ? "" : own == effective ? modeName(own) : trFormat("{} (parent)", modeName(effective))};
    if (!group) {
      item.children.clear();
      return;
    }

    if (index.size() < selection.size() && std::ranges::equal(index, selection | std::views::take(index.size()))) {
      item.expanded = true;
    }

    item.children.resize(node["files"].size());
    for (std::size_t i = 0; i < item.children.size(); ++i) {
      index.push_back(i);
      visit(visit, item.children[i], node["files"][i], index, visible && item.expanded, effective);
      index.pop_back();
    }
  };

  m_tree.roots().resize(1);
  fill(fill, m_tree.roots().front(), m_root, {}, true, Embed::Always);
  m_rows = std::move(rows);
  if (selected != m_tree.selectedRow()) {
    m_tree.setSelectedRow(selected);
  } else if (m_selected != selection) {
    inspect(selected);
  }

  m_tree.scrollToRow(selected);
}

void ResourceEditor::inspect(int row) {
  if (row < 0 || row >= int(m_rows.size())) {
    return;
  }

  m_selected = m_rows[row];
  auto& node = entry(m_selected);
  m_form.setValue("caption", node.contains("files") ? tr("Prefix") : tr("Alias"));
  m_form.setValue("alias", m_selected.empty() ? node.value("prefix", "") : nameOf(node));
  m_form.widget("embed")->setEnabled(!m_selected.empty());
  const auto selected = m_selected.empty() ? Embed::Always : mode(node);
  m_form.setValue("embed", selected == Embed::Dev ? "partial" : selected == Embed::Drop ? "false" : "true");
  static_cast<CheckBox*>(m_form.widget("embed"))->setText(modeName(selected));
  m_image = {};
  if (node.contains("files")) {
    return;
  }

  const auto path = source(m_selected);
  auto ext = path.extension().string();
  std::ranges::transform(ext, ext.begin(), [](unsigned char c) {
    return char(std::tolower(c));
  });

  if (ext == ".png") {
    m_image = Image::loadPNG(path.string());
  }

  if (ext == ".svg") {
    m_image = Image::loadSVG(path.string());
  }
}

void ResourceEditor::edit(const JsonLayoutEvent& event) {
  auto& node = entry(m_selected);
  if (node.is_string()) {
    node = Json{{"path", pathOf(node)}};
  }

  if (event.id == "embed" && !m_selected.empty()) {
    node["embed"] = event.value == "partial" ? "dev" : event.value == "false" ? "drop" : "embed";
    static_cast<CheckBox*>(m_form.widget("embed"))->setText(modeName(mode(node)));
  } else if (event.id == "alias") {
    const bool prefix = node.contains("files") && (m_selected.empty() || node.contains("prefix") || !node.contains("alias"));
    node[prefix ? "prefix" : "alias"] = event.value;
  } else {
    return;
  }

  changed();
  rebuild(m_selected);
}

void ResourceEditor::layout(Rect viewport) {
  m_viewport = viewport;
  m_dialog.poll();
  m_tools.setGeometry({viewport.x, viewport.y, viewport.width, m_tools.sizeHint().height});
  const float top = m_tools.geometry().bottom() + 10;
  const float split = viewport.width * .63f;
  const auto height = util::max(0.f, viewport.bottom() - top - 38);
  m_tree.setGeometry({viewport.x + 10, top, split - 16, height});
  m_form.setGeometry({viewport.x + split + 8, top, viewport.width - split - 18, 110});
  m_preview = {m_form.geometry().x, top + 126, m_form.geometry().width, util::max(0.f, height - 126)};
  for (auto* action : {&m_save, &m_add, &m_group}) {
    action->setEnabled(!m_file.empty());
  }

  m_remove.setEnabled(!m_selected.empty());
  m_form.setEnabled(!m_file.empty());
}

void ResourceEditor::handle(const render::InputEvent& event) {
  using enum render::InputEventType;
  if (m_dialog.isOpen()) {
    m_dialog.handle(event, m_viewport);
    return;
  }

  const Vec2 point{event.x, event.y};
  if (event.type == MouseMove) {
    m_tools.handleMouseMove(point);
  }

  if (event.type == MouseDown && event.button == 1) {
    if (m_tools.handleClick(point)) {
      return;
    }

    if (!m_tree.geometry().contains(point)) {
      m_tree.setFocused(false);
    }

    if (!m_form.geometry().contains(point)) {
      m_form.handleEvent({.type = FocusLost});
    }
  }

  if (event.type == KeyTab) {
    m_tree.setFocused(false);
  }

  if (event.type == KeyDelete && m_tree.isFocused()) {
    remove();
    return;
  }

  if (!m_tree.handleEvent(event)) {
    m_form.handleEvent(event);
  }
}

void ResourceEditor::render(render::Renderer& renderer, const Theme& theme) {
  const auto& palette = theme.palette;
  m_tools.render(renderer, theme);
  m_tree.render(renderer, theme);
  m_form.render(renderer, theme);
  renderer.drawRect(m_preview, palette.base, palette.border, theme.metrics.cornerRadius);
  if (!m_image.isNull()) {
    const auto size = m_image.fittedSize({m_preview.width - 24, m_preview.height - 24});
    renderer.drawImage({m_preview.x + (m_preview.width - size.width) / 2, m_preview.y + (m_preview.height - size.height) / 2, size.width, size.height}, m_image);
  } else {
    const auto hint = m_file.empty() ? tr("Open or create a .grc manifest") : entry(m_selected).contains("files") ? tr("Add a file or group here") : tr("No image preview");
    renderer.drawText({m_preview.x + 12, m_preview.y + 10}, hint, palette.textSecondary);
  }

  renderer.drawText({m_viewport.x + 10, m_viewport.bottom() - 26}, m_message, palette.textPrimary);
  m_dialog.render(renderer, theme);
}
} // namespace glacier
