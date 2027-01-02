#include "glacier/widgets/containers/LayoutEditor.hpp"
#include "glacier/core/Cursor.hpp"
#include "glacier/core/DiagnosticBag.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/containers/LayoutDefinition.hpp"
#include "glacier/widgets/containers/Splitter.hpp"
#include "glacier/widgets/containers/TabWidget.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/input/ScriptEditor.hpp"
#include "glacier/widgets/input/ScrollBar.hpp"

#include "ConnectionPath.hpp"
#include "glacier/core/Object.hpp"
#include "glacier/layout/BoxLayout.hpp"
#include "glacier/layout/GridLayout.hpp"
#include "glacier/layout/Spring.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/display/MultiLineLabel.hpp"
#include "glacier/widgets/input/TextEdit.hpp"
#include "widgets/containers/LayoutSelectionPriv.hpp"
#include "widgets/containers/LayoutTextPriv.hpp"
#include "widgets/core/ControlArrows.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_set>
#include <utility>
#include <vector>

namespace glacier {
namespace fs = std::filesystem;

namespace {
using Json = nlohmann::ordered_json;
constexpr std::size_t gkMaxHistory = 64;
constexpr std::size_t gkMaxFileSize = 1024UZ * 1024;
constexpr float gkGap = 8;
constexpr float gkGridStep = 8;

std::string paletteText(std::string_view name) {
  constexpr std::array builtins{trKey("Display"), trKey("Buttons"), trKey("Input"), trKey("Layout"), trKey("Custom"), trKey("Label"), trKey("Slider"), trKey("Dial"), trKey("Spring"), trKey("Spacer")};
  if (std::ranges::contains(builtins, name)) {
    return tr(name);
  }

  if (name == "TextEdit") {
    return tr("Text editor");
  }

  if (name == "MultiLineLabel") {
    return tr("Multiline label");
  }

  if (name == "LineEdit") {
    return tr("Text field");
  }

  if (name == "ProgressBar") {
    return tr("Progress");
  }

  if (name == "RadioButton") {
    return tr("Radio");
  }

  if (name == "PushButton") {
    return tr("Button");
  }

  if (name == "CheckBox") {
    return tr("Check");
  }

  return std::string(name);
}

constexpr std::array<std::string_view, 4> gkInsertTools{"Label", "LineEdit", "CheckBox", "PushButton"};

enum Edge : unsigned {
  Left = 1,
  Right = 2,
  Top = 4,
  Bottom = 8
};

struct Handle {
  Rect rect;
  unsigned edges;
  Cursor::Shape cursor;
};

auto handles(Rect r) {
  using enum Cursor::Shape;
  constexpr auto box = [](float x, float y) {
    return Rect{x - 4, y - 4, 8, 8};
  };

  const float x = r.x + r.width / 2;
  const float y = r.y + r.height / 2;
  return std::array<Handle, 8>{{{box(r.x, r.y), Left | Top, ResizeNWSE},
                                {box(r.right(), r.y), Right | Top, ResizeNESW},
                                {box(r.x, r.bottom()), Left | Bottom, ResizeNESW},
                                {box(r.right(), r.bottom()), Right | Bottom, ResizeNWSE},
                                {box(r.x, y), Left, ResizeHorizontal},
                                {box(r.right(), y), Right, ResizeHorizontal},
                                {box(x, r.y), Top, ResizeVertical},
                                {box(x, r.bottom()), Bottom, ResizeVertical}}};
}

Json newNode(std::string_view type, std::string_view baseClass) {
  if (type == "Label") {
    return "Label";
  }

  Json node{{"type", type}};
  if (!baseClass.empty()) {
    node["baseClass"] = baseClass;
  }

  if (type == "MultiLineLabel") {
    node.emplace("text", "Caption");
  } else if (type == "LineEdit" || type == "TextEdit") {
    node["placeholder"] = "Text";
  } else if (type == "PushButton" || type == "CheckBox" || type == "RadioButton") {
    node["text"] = type == "PushButton" ? "Button" : "Option";
  }

  return node;
}

Json* items(Json& root) {
  if (root.is_array()) {
    return &root;
  }

  if (root.is_object() && root.contains("children")) {
    return &root["children"];
  }

  return nullptr;
}

void visitControls(Json& root, const auto& visit) {
  std::vector<Json*> pending{&root};
  while (!pending.empty()) {
    auto* node = pending.back();
    pending.pop_back();
    if (node->is_object()) {
      visit(*node);
    }

    if (auto* children = items(*node)) {
      for (auto& child : *children) {
        pending.push_back(&child);
      }
    }
  }
}

// Keep design navigation out of the document. A rebuild replaces the widgets,
// so remember the tab key, not its index or a pointer into the old preview.
struct DesignPage {
  std::string bar;
  std::string key;
  std::vector<std::size_t> path;
};

std::vector<DesignPage> activePages(const JsonLayout& preview) {
  std::vector<DesignPage> pages;
  std::vector<const Widget*> pending{&preview};
  while (!pending.empty()) {
    const auto* item = pending.back();
    pending.pop_back();
    for (const auto& child : item->children()) {
      if (const auto* widget = dynamic_cast<const Widget*>(child.get())) {
        pending.push_back(widget);
      }
    }

    const auto* tabs = dynamic_cast<const TabWidget*>(item);
    if (tabs == nullptr || tabs->tabKey(tabs->currentIndex()).empty()) {
      continue;
    }

    auto& page = pages.emplace_back(std::string(tabs->objectName()), std::string(tabs->tabKey(tabs->currentIndex())), std::vector<std::size_t>{});
    if (page.bar.empty()) {
      for (const auto* child = item; child != &preview && child->parentWidget() != nullptr; child = child->parentWidget()) {
        const auto& siblings = child->parentWidget()->children();
        const auto position = std::ranges::find(siblings, child, &std::unique_ptr<Object>::get);
        page.path.push_back(static_cast<std::size_t>(position - siblings.begin()));
      }
    }
  }

  return pages;
}

void restorePages(JsonLayout& preview, const std::vector<DesignPage>& pages) {
  for (const auto& page : pages) {
    Object* target = page.bar.empty() ? &preview : preview.widget(page.bar);
    for (const auto slot : page.path | std::views::reverse) {
      if (target == nullptr || slot >= target->children().size()) {
        target = nullptr;
        break;
      }

      target = target->children().at(slot).get();
    }

    auto* tabs = dynamic_cast<TabWidget*>(target);
    if (tabs != nullptr && tabs->objectName() == page.bar) {
      const auto index = tabs->indexOfKey(page.key);
      if (index >= 0) {
        tabs->setCurrentIndex(index);
      }
    }
  }
}

void removeTabReferences(Json& node, const std::unordered_set<std::string>& removed) {
  if (node.value("type", "") != "TabWidget" || !node.contains("properties")) {
    return;
  }

  auto& properties = node.at("properties");
  // Only pages refer to sibling widgets. Named tabs can share a controller view.
  const bool hasPages = properties.contains("pages");
  if (hasPages) {
    auto& pages = properties.at("pages");
    for (const auto& id : removed) {
      pages.erase(id);
    }

    if (properties.contains("tabButtons")) {
      auto& buttons = properties.at("tabButtons");
      for (const auto& id : removed) {
        buttons.erase(id);
      }

      if (buttons.empty()) {
        properties.erase("tabButtons");
      }
    }

    if (properties.at("pages").empty()) {
      properties.erase("pages");
      properties.erase("visibleOn");
      return;
    }
  }

  if (!properties.contains("visibleOn")) {
    return;
  }

  auto& targets = properties.at("visibleOn");
  for (auto target = targets.begin(); target != targets.end();) {
    if (hasPages) {
      std::erase_if(target.value().get_ref<Json::array_t&>(), [&](const Json& page) {
        return removed.contains(page.get_ref<const std::string&>());
      });
    }

    if (removed.contains(target.key()) || target.value().empty()) {
      target = targets.erase(target);
    } else {
      ++target;
    }
  }

  if (targets.empty()) {
    properties.erase("visibleOn");
  }
}

Json* parentNode(Json& root, std::vector<std::size_t> path) {
  if (path.size() < 2) {
    return &root;
  }

  path.pop_back();
  return layoutSelection::selectedNode(root, path);
}

Rect placementArea(const JsonLayout& preview, const Widget* selected, bool nested) {
  return nested && selected != nullptr && selected->parentWidget() != nullptr ? selected->parentWidget()->contentsRect() : preview.rootWidget()->contentsRect();
}

Json wrapChildren(Json root, bool keepChild = true) {
  // Metadata and connections remain on the document when its single control
  // becomes a child. The control keeps its type, fallback and extension.
  Json document = Json::object();
  for (const auto* key : {"$schema", "sourceHeader", "connections"}) {
    if (root.contains(key) && (keepChild || std::string_view(key) != "connections")) {
      document.emplace(key, std::move(root.at(key)));
      root.erase(key);
    }
  }

  Json children = Json::array();
  if (keepChild) {
    children.push_back(std::move(root));
  }

  if (document.empty()) {
    return children;
  }

  document.emplace("children", std::move(children));
  return document;
}

std::string formatLayout(const Json& root) {
  if (!root.is_array()) {
    return root.dump(2);
  }

  std::string result = "[";
  for (const auto& node : root) {
    if (result.size() > 1) {
      result += ',';
    }

    result += "\n  " + node.dump();
  }

  return result + "\n]";
}

fs::path layoutPath(const fs::path& path) {
  std::error_code error;
  const auto absolute = fs::absolute(path, error);
  if (error || absolute.filename().empty()) {
    return {};
  }

  const auto directory = fs::canonical(absolute.parent_path(), error);
  return error ? fs::path{} : directory / absolute.filename();
}

struct Caption {
  std::string text;
  bool fromFile{};
};

std::optional<Caption> caption(const LayoutEditor& editor) {
  const auto path = editor.selectedPath();
  if (!editor.isValid() || path.empty()) {
    return {};
  }

  auto document = Json::parse(editor.source(), nullptr, false);
  const auto* node = layoutSelection::selectedNode(document, path);
  if (node == nullptr) {
    return {};
  }

  if (node->is_string()) {
    return Caption{.text = node->get<std::string>()};
  }

  if (!node->contains("text")) {
    return {};
  }

  return Caption{.text = node->at("text").get<std::string>(), .fromFile = node->value("textFromFile", false)};
}
} // namespace

struct LayoutEditor::WireTrace {
  detail::RoutedConnection route;
  std::size_t index;
};

LayoutEditor::~LayoutEditor() = default;

LayoutEditor::LayoutEditor(Widget* parent)
: Widget(parent, "LayoutEditor") {
  m_splitter = emplaceChild<Splitter>();
  m_source = m_splitter->emplaceChild<ScriptEditor>();
  m_source->setLanguage({.name = "JSON", .lineComment = {}, .quotes = "\"", .keywords = {"true", "false", "null"}});
  m_preview = m_splitter->emplaceChild<JsonLayout>();
  m_splitter->setWidgets(m_source, m_preview);
  m_splitter->setRatio(.32f);
  m_horizontal = emplaceChild<ScrollBar>(Orientation::Horizontal);
  m_vertical = emplaceChild<ScrollBar>(Orientation::Vertical);
  for (auto* bar : {m_horizontal, m_vertical}) {
    bar->setTabStop(false);
    bar->valueChanged.connect([this](float) {
      positionPreview();
    });
  }

  std::vector<std::string> captions;
  const auto button = [&](std::string text, auto callback) {
    captions.push_back(text);
    auto* control = emplaceChild<PushButton>(tr(text));
    control->clicked.connect(callback);
    m_buttons.push_back(control);
    return control;
  };

  constexpr std::array labels{trKey("Label"), trKey("Text field"), trKey("Check box"), trKey("Button")};
  for (std::size_t slot = 0; slot < gkInsertTools.size(); ++slot) {
    button(labels.at(slot), [this, slot] {
      insert(gkInsertTools.at(slot));
    });
  }

  m_undo = button(trKey("Undo"), [this] {
    undo();
  });

  m_redo = button(trKey("Redo"), [this] {
    redo();
  });

  m_design = button(trKey("Design"), [this] {
    setDesignMode(m_design->isChecked());
  });

  m_design->setCheckable(true);
  m_snap = button(trKey("Snap"), [] {});
  m_snap->setCheckable(true);
  m_snap->setChecked(true);
  m_remove = button(trKey("Remove"), [this] {
    removeSelection();
  });

  m_spring = button(trKey("Spring"), [this] {
    insert("Spring");
  });

  m_filter.setPlaceholderText(tr("Filter widgets"));
  m_filter.textChanged.connect([this](std::string_view) {
    m_scroll = 0;
    arrangePalette(m_paletteArea);
  });

  m_paletteButton = button(trKey("Widgets"), [this] {
    setGeometry(geometry());
  });

  m_paletteButton->setCheckable(true);
  m_paletteButton->setChecked(true);
  m_connect = button(trKey("Connect"), [this] {
    setConnectionMode(m_connect->isChecked());
  });

  m_buddies = button(trKey("Buddies"), [this] {
    setMode(m_buddies->isChecked() ? Mode::Buddies : Mode::Design);
  });

  m_tabOrder = button(trKey("Tab order"), [this] {
    setMode(m_tabOrder->isChecked() ? Mode::TabOrder : Mode::Design);
  });

  for (auto* mode : {m_connect, m_buddies, m_tabOrder}) {
    mode->setCheckable(true);
  }

  m_json = button(trKey("JSON"), [this] {
    setJsonVisible(!isJsonVisible());
  });

  m_json->setCheckable(true);
  setJsonVisible(false);
  setDesignMode(false);

  m_source->textChanged.connect([this](std::string_view source) {
    refresh(source);
  });

  m_preview->action.connect([this](const JsonLayoutEvent& event) {
    std::string line = event.id.empty() ? event.action : event.id + "  ·  " + event.action;
    if (!event.value.empty()) {
      line += "  →  " + event.value;
    }

    m_events.push_front(std::move(line));
    if (m_events.size() > 4) {
      m_events.pop_back();
    }

    action.emit(event);
  });

  m_languageChanged = translations().changed.connectScoped([this, captions = std::move(captions)] {
    for (size_t i = 0; i < captions.size(); ++i) {
      m_buttons[i]->setText(tr(captions[i]));
    }

    m_design->setText(designMode() ? tr("Preview") : tr("Design"));
    m_filter.setPlaceholderText(tr("Filter widgets"));
    for (const auto& sample : m_palette) {
      if (m_preview->factory().previewCreator(sample.name) != nullptr) {
        continue;
      }

      if (auto* label = dynamic_cast<Label*>(sample.control)) {
        label->setText(tr("Caption"));
      } else if (auto* button = dynamic_cast<AbstractButton*>(sample.control)) {
        button->setText(sample.name == "PushButton" ? tr("Button") : tr("Option"));
      } else if (auto* field = dynamic_cast<LineEdit*>(sample.control)) {
        field->setPlaceholderText(tr("Enter text"));
      } else if (auto* editor = dynamic_cast<TextEdit*>(sample.control)) {
        editor->setPlaceholderText(tr("Enter text"));
      } else if (auto* paragraph = dynamic_cast<MultiLineLabel*>(sample.control)) {
        paragraph->setText(tr("Caption"));
      }
    }

    setGeometry(geometry());
  });

  setSource("[]");
}

void LayoutEditor::setToolBarVisible(bool visible) {
  m_internalTools = visible;
  for (auto* button : m_buttons) {
    button->setVisible(visible);
  }

  setGeometry(geometry());
}

void LayoutEditor::setGeometry(const Rect& rect) {
  Widget::setGeometry(rect);
  const auto area = rect.inset(Margins::uniform(gkGap));
  for (auto* button : {m_connect, m_buddies, m_tabOrder}) {
    button->setVisible(m_internalTools && designMode());
  }

  for (auto* button : {m_paletteButton, m_snap, m_remove, m_spring}) {
    button->setVisible(m_internalTools && m_mode == Mode::Design);
  }

  const bool showPalette = paletteRequested() && (m_externalPalette || area.width >= 460);
  for (std::size_t slot = 0; slot < gkInsertTools.size(); ++slot) {
    m_buttons.at(slot)->setVisible(m_internalTools && !showPalette && (m_mode == Mode::Design || m_mode == Mode::Preview));
  }

  float x = area.x + (showPalette ? 0 : 56);
  float y = area.y;
  for (auto* control : m_buttons) {
    if (!control->isVisible()) {
      continue;
    }

    const auto width = control->sizeHint().width;
    if (x + width > area.right()) {
      x = area.x;
      y += 36;
    }

    control->setGeometry({x, y, width, 28});
    x += width + gkGap;
  }

  const float top = m_internalTools ? y + 64 : y + ((isJsonVisible() || !m_valid) ? 28 : 0);
  const float height = util::max(0.f, area.bottom() - top - 30);
  const float paletteWidth = showPalette && !m_externalPalette ? 190.f : 0.f;
  if (!m_externalPalette) {
    arrangePalette({area.right() - paletteWidth, top, paletteWidth, height});
  }

  const float offset = paletteWidth > 0 ? paletteWidth + gkGap : 0;
  m_splitter->setGeometry({area.x, top, area.width - offset, height});
  arrangePreview();
}

void LayoutEditor::setPaletteVisible(bool visible) {
  m_paletteButton->setChecked(visible);
  setGeometry(geometry());
}

bool LayoutEditor::paletteRequested() const noexcept {
  return m_mode == Mode::Design && m_paletteButton->isChecked();
}

bool LayoutEditor::isPaletteVisible() const noexcept {
  return m_paletteArea.width > 0 && m_paletteArea.height > 0;
}

Rect LayoutEditor::paletteItem(std::string_view type) const noexcept {
  for (const auto& item : m_palette) {
    if (item.name == type) {
      return item.row;
    }
  }

  return {};
}

std::string_view LayoutEditor::baseClass(std::string_view type) const {
  const auto item = std::ranges::find(m_palette, type, &Sample::name);
  return m_preview->factory().baseClass(type, item == m_palette.end() || m_preview->factory().previewCreator(item->name) != nullptr ? nullptr : item->control);
}

Size LayoutEditor::placementSize(std::string_view type) const {
  if (type == "TextEdit" || type == "MultiLineLabel") {
    return {.width = 180, .height = util::max(72.F, ((measureDefaultText("Mg").height + 3.F) * 3.F) + 16.F)};
  }

  if (type == "Spring") {
    return {64, 16};
  }

  if (type == "Dial") {
    return {80, 80};
  }

  const auto item = std::ranges::find(m_palette, type, &Sample::name);
  if (item != m_palette.end() && dynamic_cast<JsonLayout*>(item->control)) {
    return item->control->sizeHint().expandedTo({144, 32});
  }

  return {144, 32};
}

void LayoutEditor::arrangePalette(Rect area) {
  m_paletteArea = area;
  if (!isPaletteVisible()) {
    return;
  }

  const auto& factory = m_preview->factory();
  if (m_knownTypes != factory.types().size()) {
    // An earlier definition may become usable after a dependency is registered.
    // Keep existing samples stable during drags and retry unresolved entries.
    m_knownTypes = factory.types().size();
    WidgetFactory::PreviewScope previewScope;
    std::optional<WidgetFactory> snapshot;
    for (const auto& [name, category] : factory.types()) {
      if (std::ranges::find(m_palette, name, &Sample::name) != m_palette.end()) {
        continue;
      }

      Widget* sample = nullptr;
      if (const auto* preview = factory.previewCreator(name)) {
        auto control = (*preview)();
        if (control != nullptr) {
          sample = control.get();
          m_samples.adoptChild(std::move(control));
        }
      } else if (const auto* create = factory.find(name)) {
        WidgetFactory::Properties props;
        if (name == "Label" || name == "MultiLineLabel") {
          props.text = tr("Caption");
        } else if (name != "LineEdit" && name != "TextEdit") {
          props.text = name == "PushButton" ? tr("Button") : tr("Option");
        }

        props.placeholder = tr("Enter text");
        props.value = 58;
        sample = (*create)(m_samples, props).widget;
      } else if (factory.findLayout(name)) {
        // Use the same widget registry as the preview without retaining a
        // complete copy of all definitions for every thumbnail.
        if (!snapshot) {
          snapshot.emplace(factory);
        }

        auto form = std::make_unique<JsonLayout>();
        form->factory() = std::move(*snapshot);
        DiagnosticBag diagnostics(DiagnosticBag::Sink{});
        const bool loaded = form->load(LayoutDefinition{.root = {.type = name}}, diagnostics);
        *snapshot = std::move(form->factory());
        if (loaded) {
          sample = form.get();
          m_samples.adoptChild(std::move(form));
        }
      }

      if (!sample) {
        continue;
      }

      if (std::ranges::find(m_groups, category, &PaletteGroup::title) == m_groups.end()) {
        m_groups.push_back({category});
      }

      m_palette.push_back({name, category, sample});
    }
  }

  m_filter.setGeometry({area.x + 5, area.y + 4, area.width - 10, 28});
  m_sampleArea = {area.x, area.y + 36, area.width, util::max(0.f, area.height - 38)};
  for (auto& item : m_palette) {
    item.row = {};
  }

  const auto matches = [&](std::string_view name) {
    return m_filter.text().empty() || !std::ranges::search(name, m_filter.text(), [](unsigned char a, unsigned char b) {
                                         return std::tolower(a) == std::tolower(b);
                                       }).empty();
  };

  float y = m_sampleArea.y;
  for (auto& group : m_groups) {
    group.row = {};
    for (auto& item : m_palette) {
      if (item.category != group.title || (!matches(item.name) && !matches(group.title) && !matches(paletteText(item.name)) && !matches(paletteText(group.title)))) {
        continue;
      }

      if (!group.row.width) {
        group.row = {area.x + 2, y, area.width - 4, 26};
        y += 26;
      }

      if (group.collapsed) {
        continue;
      }

      float height = 34;
      if (item.name == "TextEdit") {
        height = util::max(height, measureDefaultText("Mg").height + 24.F);
      } else if (dynamic_cast<JsonLayout*>(item.control) != nullptr) {
        height = util::clamp(item.control->sizeHint().height + 6, 34.f, 96.f);
      }

      item.row = {area.x + 3, y, area.width - 9, height};
      y += height;
    }
  }

  m_maxScroll = util::max(0.f, y - m_sampleArea.bottom());
  m_scroll = util::clamp(m_scroll, 0.f, m_maxScroll);
  for (auto& group : m_groups) {
    group.row.y -= m_scroll;
  }

  for (auto& item : m_palette) {
    if (!item.row.width) {
      continue;
    }

    item.row.y -= m_scroll;
    auto preview = item.row.inset(Margins::uniform(3));
    const float labelWidth = util::min(preview.width * 0.55f, util::max(80.f, measureDefaultText(paletteText(item.name)).width + 12.f));
    preview.x += labelWidth;
    preview.width -= labelWidth;
    if (item.name == "Dial") {
      preview.x += (preview.width - preview.height) / 2;
      preview.width = preview.height;
    }

    item.control->setGeometry(preview);
  }
}

Rect LayoutEditor::paletteThumb() const noexcept {
  if (m_maxScroll <= 0 || m_sampleArea.height < 24) {
    return {};
  }

  const float height = util::max(20.f, m_sampleArea.height * m_sampleArea.height / (m_sampleArea.height + m_maxScroll));
  return {m_sampleArea.right() - 8, m_sampleArea.y + m_scroll / m_maxScroll * (m_sampleArea.height - height), 6, height};
}

bool LayoutEditor::paletteEvent(const render::InputEvent& event) {
  using enum render::InputEventType;
  const Vec2 point{event.x, event.y};
  if (event.type == MouseMove) {
    m_pointer = point;
  }

  if (m_scrollDrag && (event.type == MouseUp || event.type == FocusLost || event.type == KeyEscape || (event.type == MouseMove && event.leftButtonHeld == false))) {
    m_scrollDrag.reset();
    return event.type != FocusLost;
  }

  const auto thumb = paletteThumb();
  if (m_scrollDrag && event.type == MouseMove && thumb.height > 0 && thumb.height < m_sampleArea.height) {
    m_scroll = (point.y - m_sampleArea.y - *m_scrollDrag) * m_maxScroll / (m_sampleArea.height - thumb.height);
    arrangePalette(m_paletteArea);
    return true;
  }

  if (event.type == MouseDown && event.button == 1 && thumb.width && point.x >= thumb.x - 3 && m_sampleArea.contains(point)) {
    if (thumb.contains(point)) {
      m_scrollDrag = point.y - thumb.y;
    } else {
      m_scroll += point.y < thumb.y ? -m_sampleArea.height : m_sampleArea.height;
    }

    arrangePalette(m_paletteArea);
    return true;
  }

  if (event.type == FocusLost) {
    m_filter.setFocused(false);
  }

  if (event.type == MouseDown) {
    m_filter.setFocused(m_filter.geometry().contains(point));
    if (m_filter.isFocused()) {
      m_filter.deselect();
      m_source->setFocused(false);
      for (auto* button : m_buttons) {
        button->setFocused(false);
      }

      return true;
    }
  }

  if (m_filter.isFocused()) {
    if (event.type == KeyEscape || event.type == KeyTab || event.type == KeyEnter) {
      m_filter.setFocused(false);
      return true;
    }

    if ((event.type == TextInput || event.type == KeyPaste) && m_filter.text().size() - m_filter.selectedText().size() >= 128) {
      return true;
    }

    if (m_filter.handleEvent(event)) {
      return true;
    }
  }

  if (event.type == MouseWheel && m_pointer && m_paletteArea.contains(*m_pointer)) {
    m_scroll -= event.y * 34;
    arrangePalette(m_paletteArea);
    return true;
  }

  if (event.type != MouseDown || event.button != 1 || !m_sampleArea.contains(point)) {
    return false;
  }

  for (auto& group : m_groups) {
    if (group.row.width > 0 && group.row.contains(point)) {
      group.collapsed = !group.collapsed;
      arrangePalette(m_paletteArea);
      return true;
    }
  }

  if (m_valid && m_preview->isVisible()) {
    for (const auto& item : m_palette) {
      if (!item.row.contains(point)) {
        continue;
      }

      setConnectionMode(false);
      m_source->setFocused(false);
      m_drag = Drag{item.name, {}, {}, point - m_preview->rootWidget()->contentsRect().pos()};
      break;
    }
  }

  return true;
}

void LayoutEditor::drawPalette(render::Renderer& renderer, const Theme& theme) {
  const auto& p = theme.palette;
  const auto area = m_paletteArea;
  if (!m_externalPalette) {
    renderer.drawText({area.x, area.y - 25}, tr("Widgets"), p.textPrimary);
  }

  renderer.drawRect(area, p.surface, p.border, theme.metrics.cornerRadius);
  renderer.pushClipRect(area);
  m_filter.render(renderer, theme);
  renderer.pushClipRect(m_sampleArea);
  for (const auto& group : m_groups) {
    const auto r = group.row;
    if (!r.width) {
      continue;
    }

    renderer.drawRectFilled(r, p.surfaceHover, 3);
    const Vec2 center{r.x + 12, r.y + 13};
    const auto tip = center + (group.collapsed ? Vec2{2, 0} : Vec2{0, 2});
    for (float side : {-4.f, 4.f}) {
      renderer.drawLine(tip, center + (group.collapsed ? Vec2{-2, side} : Vec2{side, -2}), p.textPrimary);
    }

    renderer.drawText({r.x + 24, r.y + 3}, paletteText(group.title), p.textPrimary);
  }

  if (std::ranges::none_of(m_groups, [](const auto& group) {
        return group.row.width > 0;
      })) {
    renderer.drawText({area.x + 10, area.y + 48}, tr("No matching widgets"), p.textSecondary);
  }

  for (const auto& sample : m_palette) {
    const auto row = sample.row;
    if (row.width <= 0 || row.height <= 0 || row.bottom() <= m_sampleArea.y || row.y >= m_sampleArea.bottom()) {
      continue;
    }

    const bool active = (m_pointer && row.contains(*m_pointer)) || (m_drag && m_drag->type == sample.name);
    if (active) {
      renderer.drawRect(row, p.surfaceHover, p.accent, 5);
    }

    renderer.pushClipRect({row.x, row.y, sample.control->geometry().x - row.x - 1, row.height});
    const auto name = paletteText(sample.name);
    renderer.drawText({row.x + 6, row.y + row.height / 2 - 10}, name, active ? p.textPrimary : p.textSecondary);
    renderer.popClipRect();
    renderer.pushClipRect(row);
    sample.control->render(renderer, theme);
    if (sample.name == "Spring" || sample.name == "Spacer") {
      const auto rect = sample.control->geometry();
      const auto center = util::rectCenter(rect);
      Vec2 previous{rect.x, center.y};
      for (int i = 1; i <= 12; ++i) {
        const float delta = i == 12 || sample.name == "Spacer" ? 0.f : i % 2 ? 4.f : -4.f;
        const Vec2 end{rect.x + i * rect.width / 12, center.y + delta};
        renderer.drawLine(previous, end, p.accent);
        previous = end;
      }
    }

    renderer.popClipRect();
  }

  if (const auto thumb = paletteThumb(); thumb.width) {
    renderer.drawRectFilled(thumb, m_scrollDrag || (m_pointer && thumb.contains(*m_pointer)) ? p.accent : p.textSecondary, 3);
  }

  renderer.popClipRect();
  renderer.popClipRect();
}

void LayoutEditor::setJsonVisible(bool visible) {
  if (visible) {
    m_splitter->restore();
  } else {
    m_splitter->setCollapsed(Splitter::Side::First);
  }

  arrangePreview();
}

bool LayoutEditor::isJsonVisible() const noexcept {
  return m_source->isVisible();
}

void LayoutEditor::arrangePreview() {
  m_wireTraces.clear();
  m_json->setChecked(isJsonVisible());
  if (!isJsonVisible()) {
    m_source->setFocused(false);
  }

  const auto handle = m_splitter->handleRect();
  const auto area = m_splitter->geometry();
  const float logHeight = util::min(designMode() ? 68.f : 146.f, area.height * .4f);
  Rect viewport{.x = handle.right() + gkGap, .y = area.y, .width = util::max(0.F, area.right() - handle.right() - gkGap), .height = area.height - logHeight};
  const auto content = !designMode() && m_preview->isVisible() ? m_preview->sizeHint() : Size{};
  constexpr float thickness = 16;
  // A scrollbar on one axis can cause overflow on the other.
  const bool vertical = content.height > viewport.height - (content.width > viewport.width ? thickness : 0);
  if (vertical) {
    viewport.width = util::max(0.f, viewport.width - thickness);
  }

  if (content.width > viewport.width) {
    viewport.height = util::max(0.f, viewport.height - thickness);
  }

  m_preview->setGeometry(viewport);
  m_horizontal->setGeometry({viewport.x, viewport.bottom(), viewport.width, thickness});
  m_vertical->setGeometry({viewport.right(), viewport.y, thickness, viewport.height});
  m_horizontal->setPageStep(viewport.width);
  m_vertical->setPageStep(viewport.height);
  m_horizontal->setRange(0, content.width - viewport.width);
  m_vertical->setRange(0, content.height - viewport.height);
  if (designMode()) {
    m_horizontal->setPressed(false);
    m_vertical->setPressed(false);
  }

  positionPreview();
  m_source->setGeometry({.x = area.x, .y = area.y, .width = util::max(0.F, handle.x - area.x - gkGap), .height = area.height});
}

void LayoutEditor::positionPreview() {
  if (designMode() || !m_preview->rootWidget()) {
    return;
  }

  auto bounds = m_preview->contentsRect();
  bounds.x -= m_horizontal->value();
  bounds.y -= m_vertical->value();
  bounds.width += m_horizontal->maximum();
  bounds.height += m_vertical->maximum();
  m_preview->rootWidget()->setGeometry(bounds);
}

void LayoutEditor::revealFocus() {
  if (designMode()) {
    return;
  }

  auto* focused = FocusChain(*m_preview).current();
  if (!focused) {
    return;
  }

  const auto bounds = focused->geometry();
  const auto view = m_preview->contentsRect();
  m_horizontal->setValue(m_horizontal->value() + util::min(0.f, bounds.x - view.x) + util::max(0.f, bounds.right() - view.right()));
  m_vertical->setValue(m_vertical->value() + util::min(0.f, bounds.y - view.y) + util::max(0.f, bounds.bottom() - view.bottom()));
}

bool LayoutEditor::scrollPreview(const render::InputEvent& event) {
  using enum render::InputEventType;
  const Vec2 pointer{event.x, event.y};
  if (event.type == MouseMove || event.type == MouseDown) {
    m_pointer = pointer;
  }

  if (event.type == MouseLeave || event.type == FocusLost) {
    m_pointer.reset();
  }

  const auto over = [this](const Widget* widget) {
    return m_pointer && widget->isVisible() && widget->geometry().contains(*m_pointer);
  };

  if (event.type == MouseWheel && (over(m_preview) || over(m_vertical) || over(m_horizontal))) {
    if (!event.shift && over(m_preview) && m_preview->handleEvent(event)) {
      return true;
    }

    auto* bar = event.shift || !m_vertical->isVisible() || over(m_horizontal) ? m_horizontal : m_vertical;
    if (bar->isVisible()) {
      bar->setValue(bar->value() - event.y * 34);
      return true;
    }
  }

  for (auto* bar : {m_horizontal, m_vertical}) {
    if (event.type == FocusLost || event.type == MouseLeave || !bar->isVisible()) {
      bar->setHovered(false);
      bar->setPressed(false);
      continue;
    }

    if (event.type == MouseUp && bar->isPressed()) {
      bar->setPressed(false);
      return true;
    }

    if (event.type == MouseMove) {
      bar->setHovered(bar->geometry().contains(pointer));
    }

    if (event.type == MouseDown && event.button == 1 && bar->geometry().contains(pointer)) {
      const auto thumb = bar->thumbRect();
      m_grabOffset = thumb.contains(pointer) ? pointer - util::rectCenter(thumb) : Vec2{};
      bar->setPressed(true);
      bar->setValueFromPoint(pointer - m_grabOffset);
      return true;
    }

    if (event.type == MouseMove && bar->isPressed()) {
      if (event.leftButtonHeld == false) {
        bar->setPressed(false);
        return true;
      }

      bar->setValueFromPoint(pointer - m_grabOffset);
      return true;
    }
  }

  return false;
}

bool LayoutEditor::setSource(std::string source) {
  return openSource(std::move(source), {});
}

bool LayoutEditor::openSource(std::string source, const fs::path& layout) {
  if (!m_preview->factory().setTextDirectory(layout.parent_path())) {
    m_error = tr("Cannot open the layout directory");
    return false;
  }

  m_layoutPath = layout;
  m_history.clear();
  m_position = 0;
  m_source->setText(std::move(source));
  return m_valid;
}

std::string_view LayoutEditor::source() const {
  return m_source->text();
}

bool LayoutEditor::setSourceHeader(std::string_view relativePath) {
  if (!m_valid) {
    return false;
  }

  if (relativePath == m_sourceHeader) {
    return true;
  }

  auto root = Json::parse(source(), nullptr, false);
  if (root.is_array()) {
    root = Json{{"children", std::move(root)}};
  }

  if (root.is_string()) {
    root = Json{{"text", std::move(root)}};
  }

  if (!root.is_object()) {
    return false;
  }

  if (relativePath.empty()) {
    root.erase("sourceHeader");
  } else {
    root["sourceHeader"] = relativePath;
  }

  auto updated = formatLayout(root);
  if (updated.size() > gkMaxFileSize) {
    return false;
  }

  if (m_selected >= 0) {
    return replaceSelection(std::move(updated));
  }

  m_source->setText(std::move(updated));
  return m_valid;
}

void LayoutEditor::refresh(std::string_view source) {
  const bool editing = !m_history.empty() && designMode();
  if (!m_restoring) {
    if (!m_history.empty()) {
      if (m_history[m_position].source == source) {
        return;
      }

      m_history.resize(m_position + 1);
    }

    m_history.push_back({std::string(source), -1, {}});
    if (m_editingSelection) {
      m_history.back().selected = m_selected;
      m_history.back().nestedPath = m_nestedPath;
      m_editingSelection = false;
    }

    if (m_history.size() > gkMaxHistory) {
      m_history.pop_front();
    }

    m_position = m_history.size() - 1;
  }

  m_undo->setEnabled(m_position > 0);
  m_redo->setEnabled(m_position + 1 < m_history.size());
  DiagnosticBag diagnostics(DiagnosticBag::Sink{});
  m_wire = {};
  m_focusCursor = nullptr;
  m_nextTab = 0;
  m_sourceHeader.clear();
  const auto pages = editing ? activePages(*m_preview) : std::vector<DesignPage>{};
  {
    WidgetFactory::PreviewScope previewScope;
    m_valid = m_preview->load(source, diagnostics, &m_sourceHeader);
  }

  if (m_valid) {
    restorePages(*m_preview, pages);
  }

  arrangePreview();
  if (m_knownTypes != m_preview->factory().types().size()) {
    arrangePalette(m_paletteArea);
  }

  m_error = diagnostics.lastError();
  for (auto* button : m_buttons) {
    if (button != m_undo && button != m_redo && button != m_design && button != m_json) {
      button->setEnabled(m_valid);
    }
  }

  m_drag.reset();
  if (m_valid && m_mode == Mode::Design && m_history[m_position].selected >= 0) {
    select(m_history[m_position].selected, m_history[m_position].nestedPath);
  } else {
    select(-1);
  }

  if (m_valid) {
    m_events.clear();
  }

  sourceChanged.emit(source);
}

bool LayoutEditor::undo() {
  if (m_position == 0) {
    return false;
  }

  m_restoring = true;
  m_source->setText(m_history[--m_position].source);
  m_restoring = false;
  return true;
}

bool LayoutEditor::redo() {
  if (m_position + 1 >= m_history.size()) {
    return false;
  }

  m_restoring = true;
  m_source->setText(m_history[++m_position].source);
  m_restoring = false;
  return true;
}

void LayoutEditor::insert(std::string_view type) {
  auto root = Json::parse(source(), nullptr, false);
  if (!m_valid || root.is_discarded()) {
    return;
  }

  if (type == "Spring" && m_preview->isCanvas()) {
    const auto area = m_preview->rootWidget()->contentsRect();
    auto* anchor = m_preview->childAt(m_selected >= 0 ? m_selected : 0);
    if (anchor) {
      const auto r = anchor->geometry();
      place({r.right() - area.x, r.y - area.y + r.height / 2 - 8, 16, 16}, type);
    } else {
      place({0, 0, 64, 16}, type);
    }

    return;
  }

  if (designMode() && type != "Spring") {
    const float offset = 16 + 32 * (m_preview->childCount() % 7);
    const auto size = placementSize(type);
    place({16, offset, size.width, size.height}, type);
    return;
  }

  auto node = newNode(type, baseClass(type));
  if (type == "Spring" && m_selected >= 0 && items(root) && size_t(m_selected) < items(root)->size()) {
    auto& children = *items(root);
    children.insert(children.begin() + m_selected + 1, std::move(node));
    m_source->setText(formatLayout(root));
    return;
  }

  if (root.is_array()) {
    root.push_back(std::move(node));
  } else if (root.is_object() && (root.contains("children") || root.empty() || root.value("type", "") == "HBox" || root.value("type", "") == "VBox" || root.value("type", "") == "GroupBox")) {
    root["children"].push_back(std::move(node));
  } else {
    root = wrapChildren(std::move(root));
    items(root)->push_back(std::move(node));
  }

  m_source->setText(formatLayout(root));
}

void LayoutEditor::setDesignMode(bool enabled) {
  setMode(enabled ? Mode::Design : Mode::Preview);
}

bool LayoutEditor::designMode() const noexcept {
  return m_mode != Mode::Preview;
}

void LayoutEditor::setMode(Mode mode) {
  m_mode = mode;
  m_preview->setDesignView(designMode());
  m_design->setChecked(designMode());
  m_design->setText(designMode() ? tr("Preview") : tr("Design"));
  m_connect->setChecked(mode == Mode::Connections);
  m_buddies->setChecked(mode == Mode::Buddies);
  m_tabOrder->setChecked(mode == Mode::TabOrder);
  m_focusCursor = nullptr;
  m_nextTab = 0;
  m_wire = {};
  m_drag.reset();
  select(-1);
  m_source->setFocused(false);
  m_preview->handleEvent({.type = render::InputEventType::FocusLost});
  setGeometry(geometry());
}

void LayoutEditor::setSnapToGrid(bool enabled) {
  m_snap->setChecked(enabled);
}

bool LayoutEditor::snapToGrid() const noexcept {
  return m_snap->isChecked();
}

void LayoutEditor::select(int index, std::vector<size_t> nestedPath) {
  m_selected = index;
  m_remove->setEnabled(index >= 0);
  m_nestedPath = std::move(nestedPath);
}

std::vector<size_t> LayoutEditor::selectedPath() const {
  if (m_selected < 0 || m_history.empty()) {
    return {};
  }

  auto path = m_nestedPath;
  path.insert(path.begin(), size_t(m_selected));
  return path;
}

bool LayoutEditor::replaceSelection(std::string newSource) {
  if (!m_valid || m_selected < 0 || m_history.empty()) {
    return false;
  }

  if (source() == newSource) {
    return true;
  }

  return checkSelection(newSource) && commitSelection(std::move(newSource));
}

bool LayoutEditor::checkSelection(std::string_view newSource, std::string_view name, std::string_view contents) {
  DiagnosticBag diagnostics(DiagnosticBag::Sink{});
  JsonLayout candidate;
  candidate.factory() = m_preview->factory();
  const bool valid = [&] {
    const WidgetFactory::PreviewScope previewScope;
    return candidate.loadDraft(newSource, diagnostics, name, contents);
  }();

  if (!valid) {
    m_error = diagnostics.lastError();
    return false;
  }

  if (layoutSelection::selectedWidget(candidate, m_selected, m_nestedPath) == nullptr) {
    m_error = tr("The selected widget is unavailable");
    return false;
  }

  return true;
}

bool LayoutEditor::commitSelection(std::string newSource) {
  // Property edits preserve the selected control across undo and redo. A
  // placement edit still starts with no active resize handles on restoration.
  m_history.at(m_position).selected = m_selected;
  m_history.at(m_position).nestedPath = m_nestedPath;
  m_editingSelection = true;
  m_source->setText(std::move(newSource));
  return m_valid;
}

std::optional<std::string> LayoutEditor::selectedText() const {
  auto selected = caption(*this);
  if (!selected) {
    return {};
  }

  if (selected->fromFile) {
    return layoutText::readText(m_preview->factory().textDirectory(), selected->text);
  }

  return std::move(selected->text);
}

bool LayoutEditor::selectedTextFromFile() const {
  const auto selected = caption(*this);
  return selected && selected->fromFile;
}

fs::path LayoutEditor::selectedTextPath() const {
  const auto selected = caption(*this);
  if (!selected || !selected->fromFile || m_layoutPath.parent_path() != m_preview->factory().textDirectory()) {
    return {};
  }

  return layoutText::editableTextPath(m_layoutPath, selected->text);
}

bool LayoutEditor::promoteText(const fs::path& path, bool overwrite) {
  if (m_layoutPath.empty() || m_layoutPath.parent_path() != m_preview->factory().textDirectory() || !m_valid || m_selected < 0) {
    m_error = tr("Save the layout and select a widget first");
    return false;
  }

  auto document = Json::parse(source(), nullptr, false);
  auto* node = layoutSelection::selectedNode(document, selectedPath());
  if (node != nullptr && node->is_string()) {
    *node = Json{{"text", *node}};
  }

  if (node == nullptr || !node->contains("text") || node->value("textFromFile", false)) {
    m_error = tr("Select a widget with inline text");
    return false;
  }

  const auto relative = path.is_absolute() ? path.lexically_relative(m_layoutPath.parent_path()) : path;
  const auto bytes = relative.generic_u8string();
  const std::string name(bytes.begin(), bytes.end());
  // A native filename can contain bytes that do not round-trip through JSON.
  const auto encoded = Json(name).dump(-1, ' ', false, Json::error_handler_t::replace);
  if (Json::parse(encoded, nullptr, false) != name || layoutText::editableTextPath(m_layoutPath, name, true).empty()) {
    m_error = tr("Choose a text file inside the layout directory, separate from the layout");
    return false;
  }

  const auto original = node->at("text").get<std::string>();
  node->at("text") = name;
  node->update(Json{{"textFromFile", true}});
  auto linked = formatLayout(document);
  if (linked.size() > gkMaxFileSize) {
    m_error = tr("Layout exceeds 1 MiB");
    return false;
  }

  if (!checkSelection(linked, name, original)) {
    return false;
  }

  if (!layoutText::writeText(m_layoutPath, name, original, overwrite, true)) {
    m_error = tr("Cannot write the text file. Check the destination and confirm replacement if it already exists.");
    return false;
  }

  return commitSelection(std::move(linked));
}

void LayoutEditor::refreshText() {
  // External contents are independent of the layout's undo/redo history.
  m_history.at(m_position).selected = m_selected;
  m_history.at(m_position).nestedPath = m_nestedPath;
  m_restoring = true;
  refresh(source());
  m_restoring = false;
}

bool LayoutEditor::saveSelectedText(std::string_view text) {
  const auto selected = caption(*this);
  if (!selected || !selected->fromFile || m_layoutPath.parent_path() != m_preview->factory().textDirectory() || layoutText::editableTextPath(m_layoutPath, selected->text).empty()) {
    m_error = tr("The selected text file is unavailable or read-only");
    return false;
  }

  if (!checkSelection(source(), selected->text, text)) {
    return false;
  }

  if (!layoutText::writeText(m_layoutPath, selected->text, text, true, false)) {
    m_error = tr("Could not save the text file");
    return false;
  }

  refreshText();
  return m_valid;
}

void LayoutEditor::removeSelection() {
  if (!m_valid || m_selected < 0) {
    return;
  }

  auto root = Json::parse(source(), nullptr, false);
  const auto path = selectedPath();
  auto* parent = parentNode(root, path);
  if (path.empty() || parent == nullptr) {
    return;
  }

  if (auto* children = items(*parent)) {
    const auto index = path.back();
    if (index >= children->size()) {
      return;
    }

    std::unordered_set<std::string> removed;
    visitControls(children->at(index), [&](const Json& node) {
      if (node.contains("id") && !node.at("id").get_ref<const std::string&>().empty()) {
        removed.insert(node.at("id").get<std::string>());
      }
    });

    children->erase(index);
    if (root.contains("connections")) {
      auto& links = root.at("connections");
      std::erase_if(links.get_ref<Json::array_t&>(), [&](const Json& wire) {
        return wire.is_array() && wire.size() >= 3 && (removed.contains(wire.at(0).get<std::string>()) || removed.contains(wire.at(2).get<std::string>()));
      });

      if (links.empty()) {
        root.erase("connections");
      }
    }

    visitControls(root, [&](Json& node) {
      if (node.contains("buddy") && removed.contains(node.at("buddy").get<std::string>())) {
        node.erase("buddy");
      }

      removeTabReferences(node, removed);
    });
  } else if (parent == &root) {
    root = wrapChildren(std::move(root), false);
  } else {
    return;
  }

  m_history.at(m_position).selected = m_selected;
  m_history.at(m_position).nestedPath = m_nestedPath;
  m_source->setText(formatLayout(root));
}

void LayoutEditor::place(Rect rect, std::string_view type) {
  if (!m_valid || (m_selected < 0 && type.empty())) {
    return;
  }

  auto root = Json::parse(source(), nullptr, false);
  if (root.is_discarded()) {
    return;
  }

  const auto store = [](Json& node, Rect bounds, const Widget* previous = nullptr) {
    if (node.is_string()) {
      node = Json{{"text", node}};
    } else if (node.is_array()) {
      node = Json{{"children", node}};
    }

    const auto x = int(std::round(bounds.x));
    const auto y = int(std::round(bounds.y));
    // At least one coordinate distinguishes a manual layout from a vertical one.
    if (x || !y) {
      node["x"] = x;
    } else {
      node.erase("x");
    }

    if (y) {
      node["y"] = y;
    } else {
      node.erase("y");
    }

    if (!previous || previous->geometry().width != bounds.width) {
      node["width"] = int(std::round(bounds.width));
    }

    if (!previous || previous->geometry().height != bounds.height) {
      node["height"] = int(std::round(bounds.height));
    }
  };

  const bool nested = type.empty() && !m_nestedPath.empty();
  auto* parent = nested ? parentNode(root, selectedPath()) : &root;
  const auto* owner = nested ? layoutSelection::selectedWidget(*m_preview, m_selected, std::span(m_nestedPath).first(m_nestedPath.size() - 1)) : m_preview->rootWidget();
  if (parent == nullptr || owner == nullptr || (nested && items(*parent) == nullptr)) {
    return;
  }

  if (!items(root)) {
    if (m_preview->childCount() == 0) {
      root["children"] = Json::array();
    } else {
      root = wrapChildren(std::move(root));
    }
  }

  // A spring dropped between managed controls belongs to that layout.
  if (type == "Spring" && !m_preview->isCanvas()) {
    const auto* box = dynamic_cast<BoxLayout*>(m_preview->rootWidget()->layout());
    if (box && m_preview->childCount()) {
      auto& children = *items(root);
      const auto point = rect.pos() + m_preview->rootWidget()->contentsRect().pos();
      int index = 0;
      while (index < m_preview->childCount()) {
        const auto center = util::rectCenter(m_preview->childAt(index)->geometry());
        if (box->orientation() == Orientation::Horizontal ? point.x < center.x : point.y < center.y) {
          break;
        }

        ++index;
      }

      children.insert(children.begin() + index, newNode(type, baseClass(type)));
      m_source->setText(formatLayout(root));
      if (m_valid) {
        select(index);
      }

      return;
    }
  }

  // Convert a managed layout only when the first manual edit is committed.
  // Freeze sibling geometry so dragging one control leaves the others in place.
  const bool managed = nested ? dynamic_cast<const BoxLayout*>(owner->layout()) != nullptr || dynamic_cast<const GridLayout*>(owner->layout()) != nullptr : !m_preview->isCanvas();
  if (managed && parent->is_object()) {
    const auto container = parent->value("type", "");
    if (!parent->contains("baseClass") && container != "GroupBox" && container != "HeaderedGroupBox") {
      parent->erase("type");
      parent->erase("columns");
    }

    if (!parent->contains("baseClass")) {
      parent->erase("padding");
      parent->erase("spacing");
    }
  }

  auto& children = *items(*parent);
  const auto area = owner->contentsRect();
  const auto childAt = [&](std::size_t slot) {
    return nested ? layoutSelection::layoutChild(*owner, slot) : m_preview->childAt(static_cast<int>(slot));
  };

  if (managed) {
    for (std::size_t slot = 0; slot < children.size(); ++slot) {
      const auto* child = childAt(slot);
      if (child == nullptr) {
        return;
      }

      auto bounds = child->geometry();
      bounds.x -= area.x;
      bounds.y -= area.y;
      store(children.at(slot), bounds);
      children.at(slot).erase("stretch");
    }
  }

  auto index = nested ? m_nestedPath.back() : static_cast<std::size_t>(m_selected);
  if (!type.empty()) {
    index = children.size();
    children.push_back(newNode(type, baseClass(type)));
  }

  if (index >= children.size()) {
    return;
  }

  store(children.at(index), rect, childAt(index));
  if (nested) {
    replaceSelection(formatLayout(root));
    return;
  }

  m_source->setText(formatLayout(root));
  if (m_valid) {
    select(static_cast<int>(index));
  }
}

bool LayoutEditor::designEvent(const render::InputEvent& event) {
  using enum render::InputEventType;
  const Vec2 pointer{event.x, event.y};
  const auto* selected = layoutSelection::selectedWidget(*m_preview, m_selected, m_nestedPath);
  const auto area = placementArea(*m_preview, selected, !m_nestedPath.empty() && (!m_drag || m_drag->type.empty()));
  if (event.type == KeyEscape || event.type == FocusLost || event.type == MouseLeave) {
    const bool active = m_drag.has_value();
    for (std::size_t slot = 0; slot < gkInsertTools.size(); ++slot) {
      m_buttons.at(slot)->setPressed(false);
    }

    m_drag.reset();
    m_pointer.reset();
    if (!active && event.type == KeyEscape && selected) {
      select(-1);
      return true;
    }

    return active && event.type == KeyEscape;
  }

  if (!m_drag && selected && !m_source->isFocused()) {
    if (event.type == KeyDelete || event.type == KeyBackspace) {
      removeSelection();
      return true;
    }

    const float step = event.shift ? gkGridStep : 1;
    const float dx = event.type == KeyLeft ? -step : event.type == KeyRight ? step : 0;
    const float dy = event.type == KeyUp ? -step : event.type == KeyDown ? step : 0;
    if (dx != 0 || dy != 0) {
      auto bounds = selected->geometry();
      bounds.x -= area.x;
      bounds.y -= area.y;
      const auto origin = bounds.pos();
      if (dx != 0) {
        bounds.x = util::clamp(bounds.x + dx, 0.F, util::max(0.F, area.width - bounds.width));
      }

      if (dy != 0) {
        bounds.y = util::clamp(bounds.y + dy, 0.F, util::max(0.F, area.height - bounds.height));
      }

      if (bounds.pos() != origin) {
        place(bounds);
      }

      return true;
    }
  }

  if (event.type == MouseMove || event.type == MouseDown || event.type == MouseUp) {
    m_pointer = pointer;
  }

  const auto surface = m_preview->rootWidget()->contentsRect();
  const Vec2 local = pointer - surface.pos();
  if (event.type == MouseDown && event.button == 1) {
    for (std::size_t slot = 0; slot < gkInsertTools.size(); ++slot) {
      if (m_buttons.at(slot)->isVisible() && m_buttons.at(slot)->geometry().contains(pointer)) {
        m_buttons.at(slot)->setPressed(true);
        m_source->setFocused(false);
        m_drag = Drag{.type = gkInsertTools.at(slot), .original = {}, .target = {}, .anchor = local};
        return true;
      }
    }

    if (!surface.contains(pointer)) {
      return false;
    }

    m_source->setFocused(false);
    for (auto* control : m_buttons) {
      control->setFocused(false);
    }

    unsigned edges = 0;
    if (selected) {
      for (const auto handle : handles(selected->geometry())) {
        if (handle.rect.contains(pointer)) {
          edges = handle.edges;
        }
      }
    }

    if (!edges) {
      const int index = m_preview->indexAt(pointer);
      auto* selectedItem = m_preview->childAt(index);
      std::vector<size_t> path;
      for (const auto* child = m_preview->widgetAt(pointer); selectedItem != nullptr && child != nullptr && child != selectedItem; child = child->parentWidget()) {
        const auto siblings = layoutSelection::layoutChildren(*child->parentWidget());
        const auto it = std::ranges::find_if(siblings, [child](const auto& item) {
          return item.get() == child;
        });

        if (it != siblings.end()) {
          path.push_back(static_cast<size_t>(it - siblings.begin()));
        }
      }

      std::ranges::reverse(path);
      // Composite controls may also contain private implementation widgets.
      if (index >= 0 && !path.empty()) {
        auto document = Json::parse(source(), nullptr, false);
        auto* node = layoutSelection::selectedNode(document, {static_cast<std::size_t>(index)});
        std::size_t depth = 0;
        for (const auto slot : path) {
          auto* children = node != nullptr ? items(*node) : nullptr;
          if (children == nullptr || slot >= children->size()) {
            break;
          }

          node = &children->at(slot);
          ++depth;
        }

        path.resize(depth);
      }

      select(index, std::move(path));
    }

    if (const auto* target = layoutSelection::selectedWidget(*m_preview, m_selected, m_nestedPath)) {
      const auto origin = placementArea(*m_preview, target, !m_nestedPath.empty()).pos();
      auto bounds = target->geometry();
      bounds.x -= origin.x;
      bounds.y -= origin.y;
      m_drag = Drag{{}, bounds, bounds, local, edges};
    }

    return true;
  }

  if (!m_drag || (event.type != MouseMove && (event.type != MouseUp || event.button != 1))) {
    return false;
  }

  auto& drag = *m_drag;
  const auto delta = local - drag.anchor;
  auto bounds = drag.original;
  if (!drag.type.empty()) {
    const auto size = placementSize(drag.type).boundedTo(area.size());
    bounds = {local.x, local.y, size.width, size.height};
  } else if (!drag.edges) {
    bounds.x += delta.x;
    bounds.y += delta.y;
  }

  const auto snap = [&](float value) {
    return snapToGrid() ? std::round(value / gkGridStep) * gkGridStep : std::round(value);
  };

  if (!drag.edges) {
    // A blocked drag must not snap the perpendicular axis or detach a managed row.
    if (!drag.type.empty() || delta.x != 0) {
      bounds.x = util::clamp(snap(bounds.x), 0.F, util::max(0.F, area.width - bounds.width));
    }

    if (!drag.type.empty() || delta.y != 0) {
      bounds.y = util::clamp(snap(bounds.y), 0.F, util::max(0.F, area.height - bounds.height));
    }
  } else {
    const float right = bounds.right();
    if ((drag.edges & Left) != 0 && delta.x != 0) {
      bounds.x = util::clamp(snap(bounds.x + delta.x), 0.f, util::max(0.f, right - 16));
      bounds.width = right - bounds.x;
    }

    const float bottom = bounds.bottom();
    if ((drag.edges & Top) != 0 && delta.y != 0) {
      bounds.y = util::clamp(snap(bounds.y + delta.y), 0.f, util::max(0.f, bottom - 16));
      bounds.height = bottom - bounds.y;
    }

    if ((drag.edges & Right) != 0 && delta.x != 0) {
      bounds.width = util::clamp(snap(right + delta.x) - bounds.x, 16.f, util::max(16.f, area.width - bounds.x));
    }

    if ((drag.edges & Bottom) != 0 && delta.y != 0) {
      bounds.height = util::clamp(snap(bottom + delta.y) - bounds.y, 16.f, util::max(16.f, area.height - bounds.y));
    }
  }

  drag.target = bounds;
  if (event.type == MouseUp || event.leftButtonHeld == false) {
    const auto type = drag.type;
    const bool changed = bounds != drag.original;
    const bool click = type.empty() && drag.edges == 0 && delta == Vec2{} && event.type == MouseUp;
    m_drag.reset();
    for (std::size_t slot = 0; slot < gkInsertTools.size(); ++slot) {
      m_buttons.at(slot)->setPressed(false);
      if (type == gkInsertTools.at(slot) && m_buttons.at(slot)->isVisible() && m_buttons.at(slot)->geometry().contains(pointer)) {
        insert(type);
        return true;
      }
    }

    if (!type.empty() && isPaletteVisible() && paletteItem(type).contains(pointer)) {
      insert(type);
      return true;
    }

    const bool commit = type.empty() ? changed : area.contains(pointer);
    if (commit) {
      place(bounds, type);
    } else if (click) {
      // Navigate the declared tab bar without running its add, close or move actions.
      auto* tabs = dynamic_cast<TabWidget*>(m_preview->widgetAt(pointer));
      if (tabs != nullptr && tabs == selected) {
        const int index = tabs->tabAt(pointer);
        if (index >= 0 && index != tabs->currentIndex() && !tabs->tabKey(index).empty()) {
          tabs->setCurrentIndex(index);
          arrangePreview();
        }
      }
    }
  }

  return true;
}

void LayoutEditor::setConnectionMode(bool enabled) {
  if (enabled || connectionMode()) {
    setMode(enabled ? Mode::Connections : Mode::Design);
  }
}

bool LayoutEditor::connectionMode() const noexcept {
  return m_mode == Mode::Connections;
}

void LayoutEditor::openWireMenu(Vec2 point) {
  const auto signals = m_preview->signalsFor(*m_wire.source);
  const auto slots = m_preview->slotsFor(*m_wire.target);
  const auto append = [&](std::string_view signal, std::string_view slot) {
    if (!std::ranges::contains(slots, slot)) {
      return;
    }

    const bool remove = std::ranges::any_of(m_preview->connections(), [&](const auto& link) {
      return link.sender == m_wire.source->objectName() && link.receiver == m_wire.target->objectName() && link.signal == signal && link.slot == slot && !link.value;
    });

    m_wire.options.push_back({signal, slot, remove});
  };

  // Keep the control's primary actions first. Auxiliary property signals
  // only offer the setter that mirrors their value.
  for (const auto signal : signals) {
    if (signal == "visibilityChanged") {
      append(signal, "setVisible");
    } else if (signal == "enabledChanged") {
      append(signal, "setEnabled");
    } else if (signal == "textChanged" && (signal != signals.front() || dynamic_cast<Label*>(m_wire.source))) {
      append(signal, "setText");
    } else {
      for (const auto slot : slots) {
        if (slot == "setValue" && signal != "valueChanged") {
          continue;
        }

        if ((slot == "setEnabled" || slot == "setVisible" || slot == "setChecked") && signal != "toggled" && signal != "checkStateChanged") {
          continue;
        }

        append(signal, slot);
      }
    }
  }

  const auto bounds = geometry();
  if (m_wire.options.empty() || bounds.width < 1 || bounds.height < 24) {
    m_wire = {};
    return;
  }

  const float width = util::min(382.f, bounds.width);
  if (width < 365 && bounds.height >= 44) {
    m_wire.rowHeight = 44;
  }

  m_wire.visible = util::min(m_wire.count(), int(bounds.height / m_wire.rowHeight));
  const float height = m_wire.rowHeight * m_wire.visible;
  m_wire.menu = {util::clamp(point.x, bounds.x, bounds.right() - width), util::clamp(point.y, bounds.y, bounds.bottom() - height), width, height};
}

namespace {
detail::ConnectionEndpoint endpoint(const Widget& widget) {
  if (const auto radius = widget.connectionRadius()) {
    const auto center = util::rectCenter(widget.geometry());
    return {{center.x - *radius, center.y - *radius, *radius * 2, *radius * 2}, true};
  }

  return {widget.geometry()};
}
} // namespace

Widget* LayoutEditor::connectionTarget(Vec2 point) const {
  auto* hit = m_preview->widgetAt(point);
  return hit && endpoint(*hit).contains(point) ? hit : nullptr;
}

std::optional<std::size_t> LayoutEditor::wireAt(Vec2 point) const {
  if (!m_preview->geometry().contains(point)) {
    return std::nullopt;
  }

  constexpr float radius = 6.F;
  float nearest = radius * radius;
  std::optional<std::size_t> hit;
  for (const auto& [route, index] : m_wireTraces | std::views::reverse) {
    if (route.badge.width > 0 && route.badge.contains(point)) {
      return index;
    }

    auto previous = route.path.start;
    route.path.sample(radius, [&](Vec2 next) {
      const auto segment = next - previous;
      const auto length = util::lengthSqr(segment);
      if (length > 0) {
        const auto fraction = util::clamp(util::dot(point - previous, segment) / length, 0.F, 1.F);
        const auto distance = util::lengthSqr(point - (previous + util::mul(segment, fraction)));
        if (distance < nearest) {
          nearest = distance;
          hit = index;
        }
      }

      previous = next;
      return nearest > 0;
    });
  }

  return hit;
}

bool LayoutEditor::disconnectWire(std::size_t index) {
  auto root = Json::parse(source(), nullptr, false);
  const auto links = root.find("connections");
  // JsonLayout appends links internal to reusable components after the document's own links.
  if (links == root.end() || index >= links->size()) {
    return false;
  }

  links->erase(index);
  if (links->empty()) {
    root.erase(links);
  }

  m_source->setText(formatLayout(root));
  return true;
}

bool LayoutEditor::connectionEvent(const render::InputEvent& event) {
  using enum render::InputEventType;
  if (event.type == KeyEscape || event.type == FocusLost || event.type == Resize) {
    m_wire = {};
    return event.type == KeyEscape;
  }

  const Vec2 point{event.x, event.y};
  if (m_wire.target) {
    const auto select = [&](int index) {
      m_wire.selected = util::clamp(index, 0, m_wire.count() - 1);
      m_wire.first = util::clamp(m_wire.first, m_wire.selected - m_wire.visible + 1, m_wire.selected);
    };

    const auto accept = [&] {
      const auto option = m_wire.options[m_wire.selected];
      toggleConnection(option.signal, option.slot);
      m_wire = {};
    };

    if (event.type == KeyEnter || event.type == KeySpace) {
      accept();
    } else if (event.type == KeyDown || event.type == KeyUp) {
      select(m_wire.selected + (event.type == KeyDown ? 1 : -1));
    } else if (event.type == KeyHome || event.type == KeyEnd) {
      select(event.type == KeyHome ? 0 : m_wire.count() - 1);
    } else if (event.type == MouseWheel && event.y != 0) {
      m_wire.first = util::clamp(m_wire.first + (event.y < 0 ? 1 : -1), 0, m_wire.count() - m_wire.visible);
      select(util::clamp(m_wire.selected, m_wire.first, m_wire.first + m_wire.visible - 1));
    } else if (event.type == MouseDown || event.type == MouseMove) {
      if (!m_wire.menu.contains(point) || (event.type == MouseDown && event.button != 1)) {
        if (event.type == MouseDown) {
          m_wire = {};
        }
      } else if (m_wire.scrollable() && point.x >= m_wire.menu.right() - 20) {
        if (event.type == MouseDown) {
          const bool up = point.y < util::rectCenter(m_wire.menu).y;
          select(up ? m_wire.first - 1 : m_wire.first + m_wire.visible);
        }
      } else {
        select(m_wire.first + int((point.y - m_wire.menu.y) / m_wire.rowHeight));
        if (event.type == MouseDown) {
          accept();
        }
      }
    }

    return true;
  }

  if (m_wire.connection) {
    if ((event.type == KeyDelete || event.type == KeyBackspace) && !m_source->isFocused()) {
      return disconnectWire(*m_wire.connection);
    }

    if (event.type == MouseUp && event.button == m_wire.button) {
      m_wire.button = 0;
      if (event.button == 3 && wireAt(point) == m_wire.connection) {
        return disconnectWire(*m_wire.connection);
      }

      return true;
    }
  }

  if (event.type == MouseMove) {
    m_wire.point = point;
    return m_wire.source != nullptr;
  }

  if (event.type == MouseDown && (event.button == 1 || event.button == 3)) {
    m_wire = {};
    m_wire.connection = wireAt(point);
    if (m_wire.connection) {
      m_source->setFocused(false);
      m_wire.button = event.button;
      return true;
    }

    auto* hit = connectionTarget(point);
    if (!hit || (!dynamic_cast<Label*>(hit) && m_preview->signalsFor(*hit).empty())) {
      return false;
    }

    m_wire.source = hit;
    m_wire.point = point;
    m_wire.button = event.button;
    return true;
  }

  if (event.type != MouseUp || event.button != m_wire.button || !m_wire.source) {
    return false;
  }

  auto* target = connectionTarget(point);
  if (!target || target == m_wire.source) {
    m_wire = {};
    return true;
  }

  m_wire.target = target;
  openWireMenu(point);
  return true;
}

void LayoutEditor::toggleConnection(std::string_view signal, std::string_view slot) {
  auto root = Json::parse(source(), nullptr, false);
  if (root.is_array()) {
    root = Json{{"children", std::move(root)}};
  }

  Json* sender = nullptr;
  Json* receiver = nullptr;
  const auto locate = [&](auto&& self, Json& node, Widget& widget) -> void {
    if (&widget == m_wire.source) {
      sender = &node;
    }

    if (&widget == m_wire.target) {
      receiver = &node;
    }

    if (auto* children = items(node)) {
      for (size_t i = 0; i < children->size(); ++i) {
        if (auto* child = layoutSelection::layoutChild(widget, i)) {
          self(self, (*children)[i], *child);
        }
      }
    }
  };

  locate(locate, root, *m_preview->rootWidget());
  if (!sender || !receiver) {
    return;
  }

  int next = 1;
  const auto id = [&](Json& node) {
    if (node.is_string()) {
      node = Json{{"text", node}};
    }

    if (node.is_array()) {
      node = Json{{"children", node}};
    }

    auto name = node.value("id", "");
    if (name.empty()) {
      do {
        name = std::format("widget{}", next++);
      } while (m_preview->widget(name));
      node["id"] = name;
    }

    return name;
  };

  const auto destination = id(*receiver);
  if (slot == "buddy") {
    if (sender->is_string()) {
      *sender = Json{{"text", *sender}};
    }

    if (sender->value("buddy", "") == destination) {
      sender->erase("buddy");
    } else {
      (*sender)["buddy"] = destination;
    }
  } else {
    const auto from = id(*sender);
    auto& links = root["connections"];
    if (links.is_null()) {
      links = Json::array();
    }

    const Json link = Json::array({from, signal, destination, slot});
    const auto found = std::find(links.begin(), links.end(), link);
    if (found == links.end()) {
      links.push_back(link);
    } else {
      links.erase(found);
    }

    if (links.empty()) {
      root.erase("connections");
    }
  }

  m_source->setText(formatLayout(root));
}

void LayoutEditor::paintLinks(render::Renderer& renderer, const Theme& theme) {
  const auto& p = theme.palette;
  renderer.pushClipRect(m_preview->geometry());
  m_wireTraces.clear();
  detail::ConnectionRouter router(m_preview->geometry());
  const auto arrow = [&](detail::ConnectionEndpoint from, detail::ConnectionEndpoint to, std::string_view label, Color color, size_t index = 0, size_t count = 1) {
    const auto [path, badge] = router.routeEndpoints(from, to, index, count, label.empty() ? 0 : renderer.measureText(label).width + 16);
    const auto a = path.start;
    const auto b = path.end;
    renderer.drawBezier(a, path.first, path.second, b, color, 2);
    renderer.drawRectFilled({a.x - 3, a.y - 3, 6, 6}, color, 3);
    const auto back = path.arrowBack;
    for (float side : {-4.f, 4.f}) {
      renderer.drawLine(b, b + Vec2{7 * back.x - side * back.y, 7 * back.y + side * back.x}, color, 2);
    }

    if (badge.width) {
      renderer.drawRect(badge, p.surface, color, 8);
      renderer.drawCenteredText(badge, label, p.textPrimary);
    }

    return detail::RoutedConnection{.path = path, .badge = badge};
  };

  const auto stops = FocusChain(*m_preview).controls();
  if (connectionMode() || m_mode == Mode::Buddies) {
    for (const auto* stop : stops) {
      router.reserveEndpoint(endpoint(*stop));
    }
  }

  const auto draw = [&](auto&& self, Widget& widget) -> void {
    if (!widget.isVisible()) {
      return;
    }

    const Rect r = widget.geometry();
    if (const auto* spring = dynamic_cast<Spring*>(&widget); spring && m_mode == Mode::Design) {
      const auto* box = dynamic_cast<BoxLayout*>(widget.parentWidget()->layout());
      const bool horizontal = box ? box->orientation() == Orientation::Horizontal : spring->horizontal();
      const float span = horizontal ? r.width : r.height;
      const float inset = util::min(6.f, span / 4);
      const float extent = span - inset * 2;
      const auto point = [&](float along, float offset) {
        return horizontal ? Vec2{r.x + inset + along, r.y + r.height / 2 + offset} : Vec2{r.x + r.width / 2 + offset, r.y + inset + along};
      };

      for (float end : {0.f, extent}) {
        renderer.drawLine(point(end, -6), point(end, 6), p.accent);
      }

      const int count = util::clamp(int(extent / 7), 2, 64);
      auto last = point(0, 0);
      for (int i = 1; i <= count; ++i) {
        auto next = point(extent * i / count, i == count ? 0 : i % 2 ? 4 : -4);
        renderer.drawLine(last, next, p.accent);
        last = next;
      }
    }

    if (const auto* label = dynamic_cast<Label*>(&widget); m_mode == Mode::Buddies && label && label->buddyId()) {
      const auto target = std::ranges::find(stops, label->buddyId(), &Widget::objectId);
      if (target != stops.end()) {
        arrow(endpoint(widget), endpoint(**target), tr("Buddy"), Color::fromHex(0x70e4bc));
      }
    }

    for (const auto& node : widget.children()) {
      if (auto* child = dynamic_cast<Widget*>(node.get())) {
        self(self, *child);
      }
    }
  };

  draw(draw, *m_preview);
  if (connectionMode()) {
    struct Group {
      size_t count{};
      size_t next{};
    };

    std::map<std::pair<std::string_view, std::string_view>, Group> groups;
    const auto group = [&](const LayoutConnection& link) -> Group& {
      return groups[std::minmax(link.sender, link.receiver)];
    };

    for (const auto& link : m_preview->connections()) {
      ++group(link).count;
    }

    const auto& links = m_preview->connections();
    for (std::size_t index = 0; index < links.size(); ++index) {
      const auto& link = links.at(index);
      auto& lanes = group(link);
      auto* from = m_preview->widget(link.sender);
      auto* to = m_preview->widget(link.receiver);
      if (from && to) {
        const auto color = m_wire.connection == index ? p.danger : p.accent;
        const auto route = arrow(endpoint(*from), endpoint(*to), link.signal + " → " + link.slot, color, lanes.next++, lanes.count);
        m_wireTraces.push_back({.route = route, .index = index});
      }
    }
  }

  if (m_wire.source) {
    auto* target = m_wire.target ? m_wire.target : connectionTarget(m_wire.point);
    auto end = target ? endpoint(*target) : detail::ConnectionEndpoint{{m_wire.point.x, m_wire.point.y, 0, 0}};
    const auto signals = m_preview->signalsFor(*m_wire.source);
    const auto label = m_mode == Mode::Buddies ? tr("Buddy") : signals.empty() ? std::string{} : std::string(signals.front()) + " → …";
    if (target != m_wire.source) {
      arrow(endpoint(*m_wire.source), end, label, m_mode == Mode::Buddies ? Color::fromHex(0x70e4bc) : p.accent);
    }
  }

  if (m_mode == Mode::TabOrder || m_mode == Mode::Buddies) {
    paintFocusEdit(renderer, theme);
  }

  renderer.popClipRect();
  if (m_wire.target) {
    const auto menu = m_wire.menu;
    renderer.drawDropShadow(menu, 6);
    renderer.drawRect(menu, p.surface, p.border, 6);
    renderer.pushClipRect(menu);
    const bool scroll = m_wire.scrollable();
    const float width = menu.width - (scroll ? 20.f : 0);
    Rect row{menu.x, menu.y, width, m_wire.rowHeight};
    for (int i = m_wire.first; i < m_wire.first + m_wire.visible; ++i) {
      const auto& option = m_wire.options[i];
      if (i == m_wire.selected) {
        renderer.drawRectFilled(row, p.surfaceHover, 4);
      }

      const auto slot = option.remove ? trFormat("Remove {}", option.slot) : std::string(option.slot);
      const auto color = option.remove ? p.danger : p.textPrimary;
      renderer.pushClipRect(row);
      if (row.height > 24) {
        renderer.drawText({row.x + 8, row.y + 2}, option.signal, p.textSecondary);
        renderer.drawText({row.x + 20, row.y + 22}, slot, color);
      } else {
        renderer.drawText({row.x + 8, row.y + 2}, option.signal, p.textSecondary);
        renderer.drawText({row.x + 162, row.y + 2}, "→", p.accent);
        renderer.drawText({row.x + 184, row.y + 2}, slot, color);
      }

      renderer.popClipRect();
      row.y += row.height;
    }

    if (scroll) {
      const Rect rail{menu.x + width, menu.y, 20, menu.height};
      renderer.drawRectFilled(rail, p.base, 4);
      detail::drawArrow(renderer, {rail.x, rail.y, 20, 20}, detail::Arrow::Up, m_wire.first ? p.accent : p.textDisabled);
      detail::drawArrow(renderer, {rail.x, rail.bottom() - 20, 20, 20}, detail::Arrow::Down, m_wire.first + m_wire.visible < m_wire.count() ? p.accent : p.textDisabled);
    }

    renderer.popClipRect();
  }
}

void LayoutEditor::paintSelection(render::Renderer& renderer, const Theme& theme) {
  const auto& p = theme.palette;
  const auto* selected = layoutSelection::selectedWidget(*m_preview, m_selected, m_nestedPath);
  const auto area = placementArea(*m_preview, selected, !m_nestedPath.empty() && (!m_drag || m_drag->type.empty()));
  if (!selected && !m_drag) {
    return;
  }

  Rect bounds{};
  if (m_drag) {
    if (!m_drag->type.empty() && (!m_pointer || !area.contains(*m_pointer))) {
      return;
    }

    bounds = m_drag->target;
    bounds.x += area.x;
    bounds.y += area.y;
  } else {
    bounds = selected->geometry();
  }

  renderer.pushClipRect(area);
  auto tint = p.accent;
  tint.a = m_drag ? .22f : .08f;
  renderer.drawRect(bounds, tint, p.accent, 3, 1.5f);
  if (m_pointer && bounds.contains(*m_pointer)) {
    renderer.requestCursor(Cursor::Shape::Move);
  }

  for (const auto handle : handles(bounds)) {
    renderer.drawRect(handle.rect, p.accent, p.base, 2);
    if ((m_drag && m_drag->edges == handle.edges) || (m_pointer && handle.rect.contains(*m_pointer))) {
      renderer.requestCursor(handle.cursor);
    }
  }

  renderer.popClipRect();
}

bool LayoutEditor::load(const fs::path& path) {
  const auto layout = layoutPath(path);
  std::error_code error;
  if (layout.empty() || !fs::is_regular_file(layout, error)) {
    m_error = tr("Could not open the layout");
    return false;
  }

  std::ifstream file(layout, std::ios::binary | std::ios::ate);
  const std::streamoff length = file.tellg();
  if (!file || length < 0 || std::cmp_greater(length, gkMaxFileSize)) {
    m_error = tr("Cannot open layout or file exceeds 1 MiB");
    return false;
  }

  std::string text(static_cast<size_t>(file.tellg()), '\0');
  if (!file.seekg(0).read(text.data(), std::streamsize(text.size()))) {
    m_error = tr("Could not read the layout");
    return false;
  }

  return openSource(std::move(text), layout);
}

bool LayoutEditor::save(const fs::path& path) {
  if (!m_valid) {
    return false;
  }

  if (source().size() > gkMaxFileSize) {
    m_error = tr("Layout exceeds 1 MiB");
    return false;
  }

  const auto layout = layoutPath(path);
  if (layout.empty()) {
    m_error = tr("Cannot open the layout directory");
    return false;
  }

  // Save As preserves relative paths. Validate them at the destination before
  // creating a document that cannot be previewed or replacing another layout.
  const auto directory = layout.parent_path();
  const auto& sourceDirectory = m_preview->factory().textDirectory();

  // Never replace an input with the document that depends on it, including
  // text referenced through a custom widget or a different filename alias.
  std::error_code error;
  const bool exists = fs::exists(layout, error);
  if (error) {
    m_error = tr("Cannot inspect the layout destination");
    return false;
  }

  for (const auto& name : m_preview->m_textFiles) {
    if (name.starts_with(":/")) {
      continue;
    }

    const fs::path relative(std::u8string(name.begin(), name.end()));
    const auto replacesFile = [&](const fs::path& folder) {
      const auto file = folder / relative;
      return file.lexically_normal() == layout || (exists && fs::equivalent(file, layout, error));
    };

    if (replacesFile(directory) || (!sourceDirectory.empty() && sourceDirectory != directory && replacesFile(sourceDirectory))) {
      m_error = tr("Choose a layout destination separate from its text files");
      return false;
    }
  }

  const bool relocating = !m_preview->m_textFiles.empty() && sourceDirectory != directory;
  if (relocating) {
    const WidgetFactory::PreviewScope previewScope;
    JsonLayout candidate;
    candidate.factory() = m_preview->factory();
    DiagnosticBag diagnostics(DiagnosticBag::Sink{});
    if (!candidate.factory().setTextDirectory(directory) || !candidate.load(source(), diagnostics)) {
      m_error = diagnostics.hasErrors() ? diagnostics.lastError() : tr("Cannot open the layout directory");
      return false;
    }
  }

  // Stage on the same filesystem so a failed write leaves the original intact.
  auto staging = layout;
  staging += ".saving";
  std::error_code ec;
  if (!fs::create_directory(staging, ec)) {
    m_error = tr("Could not create a temporary directory beside the layout");
    return false;
  }

  const auto temporary = staging / "layout.json";
  std::ofstream output(temporary, std::ios::binary);
  output << source();
  output.close();
  if (output) {
    fs::rename(temporary, layout, ec);
  }

  const bool saved = output && !ec;
  fs::remove(temporary, ec);
  fs::remove(staging, ec);
  if (!saved || !m_preview->factory().setTextDirectory(directory)) {
    m_error = tr("Could not save the layout");
    return false;
  }

  m_layoutPath = layout;
  m_error.clear();
  if (relocating) {
    refreshText();
  }

  return m_valid;
}

bool LayoutEditor::handleEvent(const render::InputEvent& event) {
  using enum render::InputEventType;
  if (!isVisible() || !isEnabled()) {
    m_preview->handleEvent({.type = FocusLost});
    return false;
  }

  if (!designMode() && !m_source->isFocused() && (event.type == KeyUndo || event.type == KeyRedo)) {
    return false;
  }

  if (event.type == KeyUndo) {
    return undo();
  }

  if (event.type == KeyRedo) {
    return redo();
  }

  if (!m_externalPalette && isPaletteVisible() && !m_drag && !m_wire.source && !m_splitter->isDragging() && paletteEvent(event)) {
    return true;
  }

  if (designMode() && m_preview->isVisible() && m_valid && !m_splitter->isDragging()) {
    if (connectionMode() ? connectionEvent(event) : m_mode == Mode::Design ? designEvent(event) : focusEditEvent(event)) {
      return true;
    }
  }

  if (event.type == KeyTab && (!m_source->isFocused() || event.shift)) {
    const bool handled = FocusChain(*this).handleEvent(event);
    revealFocus();
    return handled;
  }

  if (event.type == KeyEscape && m_source->isFocused()) {
    m_source->setFocused(false);
    return true;
  }

  if (event.type == FocusLost || event.type == MouseLeave) {
    m_splitter->handleMouseUp();
    m_splitter->setHovered(false);
    m_source->setHovered(false);
    for (auto* control : m_buttons) {
      if (event.type == FocusLost) {
        control->setFocused(false);
      }

      control->setHovered(false);
      control->setPressed(false);
    }
  }

  const Vec2 pointer{event.x, event.y};
  if (event.type == MouseDown && event.button == 1 && m_splitter->handleMouseDown(pointer)) {
    arrangePreview();
    return true;
  }

  if (event.type == MouseUp && m_splitter->isDragging()) {
    m_splitter->handleMouseUp();
    return true;
  }

  if (event.type == MouseMove) {
    m_splitter->handleMouseMove(pointer);
    m_source->setHovered(!m_splitter->isDragging() && m_source->geometry().contains(pointer));
    if (m_splitter->isDragging()) {
      arrangePreview();
      return true;
    }
  }

  if (!designMode() && scrollPreview(event)) {
    return true;
  }

  bool toolbar = false;
  for (auto* control : m_buttons) {
    if (!control->isVisible()) {
      continue;
    }

    if ((event.type == KeyEnter || event.type == KeySpace) && control->isFocused() && control->isEnabled()) {
      control->click();
      return true;
    }

    const bool inside = control->geometry().contains(pointer) && control->isEnabled();
    if (event.type == MouseMove) {
      control->setHovered(inside);
    }

    if (event.type == MouseDown && event.button == 1) {
      control->setFocused(inside);
      control->setPressed(inside);
      toolbar |= inside;
    }

    if (event.type == MouseUp && event.button == 1 && control->isPressed()) {
      control->setPressed(false);
      if (inside) {
        control->click();
      }

      return true;
    }
  }

  const bool edited = isJsonVisible() && m_source->handleEvent(event);
  if (edited && event.type != MouseDown) {
    return true;
  }

  return (!designMode() && m_preview->handleEvent(event)) || edited || toolbar;
}

void LayoutEditor::render(render::Renderer& renderer, const Theme& theme) {
  if (!isVisible()) {
    return;
  }

  renderer.pushClipRect(geometry());
  Widget::render(renderer, theme);
  if (!m_externalPalette && isPaletteVisible()) {
    if (m_knownTypes != m_preview->factory().types().size()) {
      arrangePalette(m_paletteArea);
    }

    drawPalette(renderer, theme);
  }

  if (designMode() && m_preview->isVisible() && m_valid) {
    paintLinks(renderer, theme);
    if (m_mode == Mode::Design) {
      paintSelection(renderer, theme);
    }
  }

  if (m_splitter->isHovered() || m_splitter->isDragging()) {
    renderer.requestCursor(Cursor::Shape::ResizeHorizontal);
  }

  renderer.popClipRect();
}

void LayoutEditor::paint(render::Renderer& renderer, const Theme& theme) {
  const auto& p = theme.palette;
  const auto area = geometry().inset(Margins::uniform(gkGap));
  const auto sourceRect = m_source->geometry();
  auto previewRect = m_preview->geometry();
  if (m_horizontal->isVisible()) {
    previewRect.height += m_horizontal->geometry().height;
  }

  if (m_vertical->isVisible()) {
    previewRect.width += m_vertical->geometry().width;
  }

  if (m_internalTools && !paletteRequested()) {
    renderer.drawText({area.x, area.y + 4}, tr("Insert"), p.textSecondary);
  }

  if (isJsonVisible()) {
    renderer.drawText({sourceRect.x, sourceRect.y - 25}, tr("Layout JSON"), p.textPrimary);
  }

  if (!m_preview->isVisible()) {
    return;
  }

  if (m_internalTools || isJsonVisible() || !m_valid) {
    renderer.drawText({previewRect.x, previewRect.y - 25}, !m_valid ? tr("Last valid preview") : designMode() ? tr("Design surface") : tr("Live preview"), p.textPrimary);
  }

  renderer.drawRect(previewRect, p.base, p.border, theme.metrics.cornerRadius, theme.metrics.borderWidth);
  if (designMode()) {
    if (m_mode == Mode::Design && snapToGrid() && m_valid) {
      auto dot = p.textSecondary;
      dot.a = .22f;
      const auto area = m_preview->rootWidget()->contentsRect();
      constexpr int spacing = static_cast<int>(gkGridStep * 2);

      for (int top = spacing; static_cast<float>(top) < area.height; top += spacing) {
        for (int left = spacing; static_cast<float>(left) < area.width; left += spacing) {
          renderer.drawRectFilled({.x = area.x + static_cast<float>(left), .y = area.y + static_cast<float>(top), .width = 1.5F, .height = 1.5F}, dot);
        }
      }
    }

    std::string hint = tr("Drag a control here or select one to move it.");
    std::string keys = tr("Arrows move by 1 px. Shift moves by 8 px.");
    if (connectionMode()) {
      hint = tr("Drag between widgets to connect a signal and a slot.");
      keys = tr("Right-click a wire or select it and press Delete. Escape cancels.");
    } else if (m_mode == Mode::Buddies) {
      hint = tr("Drag from a label to its buddy, or click each in turn. Repeat to unlink.");
      keys = tr("Use Tab or arrows to navigate, Enter to choose and Escape to cancel.");
    } else if (m_mode == Mode::TabOrder) {
      hint = trFormat("Click controls in focus order. Next position is {}.", m_nextTab + 1);
      keys = tr("Tab or arrows navigate. Enter assigns. Right-click or Space toggles a stop. Escape restarts.");
    }

    if (auto* selected = m_preview->childAt(m_selected)) {
      const auto origin = m_preview->rootWidget()->contentsRect().pos();
      auto bounds = selected->geometry();
      bounds.x -= origin.x;
      bounds.y -= origin.y;
      if (m_drag && m_drag->type.empty()) {
        bounds = m_drag->target;
      }

      hint = trFormat("{}     X {:.0f}    Y {:.0f}     {:.0f} × {:.0f}", selected->styleType(), bounds.x, bounds.y, bounds.width, bounds.height);
    }

    renderer.pushClipRect({previewRect.x, previewRect.bottom(), previewRect.width, 68});
    renderer.drawText({previewRect.x, previewRect.bottom() + 10}, hint, p.textPrimary);
    renderer.drawText({previewRect.x, previewRect.bottom() + 36}, keys, p.textSecondary);
    renderer.popClipRect();
  } else {
    const float y = previewRect.bottom() + 30;
    const Rect log{previewRect.x, y, previewRect.width, util::max(0.f, sourceRect.bottom() - y)};
    renderer.drawText({log.x, y - 24}, tr("Events"), p.textPrimary);
    renderer.drawRect(log, p.base, p.border, theme.metrics.cornerRadius, theme.metrics.borderWidth);
    renderer.pushClipRect(log.inset(Margins::uniform(3)));
    if (m_events.empty()) {
      renderer.drawText({log.x + 10, y + 9}, tr("Interact with the preview to see events."), p.textSecondary);
    }

    for (size_t i = 0; i < m_events.size(); ++i) {
      renderer.drawText({log.x + 10, y + 9 + i * 24}, m_events[i], i == 0 ? p.accent : p.textSecondary);
    }

    renderer.popClipRect();
  }

  renderer.drawText({area.x, area.bottom() - 21}, m_error.empty() ? tr("Layout valid") : m_error, m_error.empty() ? p.success : p.danger);
}

LayoutPalette::LayoutPalette(LayoutEditor& editor)
: m_editor(editor) {
  m_editor.m_externalPalette = true;
  m_editor.setGeometry(m_editor.geometry());
}

LayoutPalette::~LayoutPalette() {
  m_editor.m_externalPalette = false;
  m_editor.setGeometry(m_editor.geometry());
}

void LayoutPalette::setGeometry(const Rect& rect) {
  Widget::setGeometry(rect);
  m_editor.arrangePalette(rect);
}

void LayoutPalette::render(render::Renderer& renderer, const Theme& theme) {
  if (isVisible() && m_editor.paletteRequested()) {
    if (m_editor.m_knownTypes != m_editor.preview().factory().types().size()) {
      m_editor.arrangePalette(geometry());
    }

    m_editor.drawPalette(renderer, theme);
  }
}

bool LayoutPalette::handleEvent(const render::InputEvent& event) {
  if (!isEnabled() || !isVisible() || !m_editor.paletteRequested() || m_editor.m_wire.source) {
    return false;
  }

  if (m_editor.m_drag) {
    return false;
  }

  return m_editor.paletteEvent(event);
}
} // namespace glacier
