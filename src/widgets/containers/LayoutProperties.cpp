#include "glacier/widgets/containers/LayoutProperties.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/util/Math.hpp"

#include "glacier/core/Translation.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/containers/LayoutEditor.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include "glacier/widgets/input/DialStyle.hpp"
#include "glacier/widgets/input/ScrollBar.hpp"

#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>
#include <set>
#include <span>

namespace glacier {
namespace {
using Json = nlohmann::ordered_json;
using Path = std::vector<size_t>;
constexpr float ROW_HEIGHT = 25;
constexpr float RESET_WIDTH = 23;

Json* selectedNode(Json& document, const Path& path) {
  Json* node = &document;
  for (const auto index : path) {
    if (node->contains("children")) {
      node = &node->at("children");
    }

    if (!node->is_array()) {
      return node == &document && path.size() == 1 && index == 0 ? node : nullptr;
    }

    if (index >= node->size()) {
      return nullptr;
    }

    node = &node->at(index);
  }

  return path.empty() ? nullptr : node;
}

enum class Kind {
  Information,
  DialStyle,
  Group,
  Boolean,
  Text,
  Number,
  CheckState,
  Horizontal,
  Vertical
};

std::span<const std::string_view> choices(Kind kind) {
  static constexpr std::string_view horizontal[]{trKey("left"), trKey("center"), trKey("right")};
  static constexpr std::string_view vertical[]{trKey("top"), trKey("center"), trKey("bottom")};
  static constexpr std::string_view states[]{trKey("unchecked"), trKey("partial"), trKey("checked")};
  switch (kind) {
  case Kind::Horizontal:
    return horizontal;
  case Kind::Vertical:
    return vertical;
  case Kind::CheckState:
    return states;
  case Kind::DialStyle:
    return DIAL_STYLE_NAMES;
  default:
    return {};
  }
}

struct Property {
  std::string key;
  Kind kind;
  std::string value;
  bool specified{};
  std::unique_ptr<ComboBox> combo{};

  void translateChoices() {
    const auto values = choices(kind);
    if (values.empty()) {
      return;
    }

    if (!combo) {
      combo = std::make_unique<ComboBox>();
    }

    std::vector<std::string> labels;
    for (const auto key : values) {
      labels.push_back(tr(key));
    }

    combo->setItems(std::move(labels));
    combo->setCurrentIndex(int(std::ranges::find(values, value) - values.begin()));
  }
};

// The inspector describes the properties accepted by LayoutDecoder. Derived
// groups come first, followed by the fields shared with each base class.
std::vector<Property> describe(const Json& node, const std::string& type, const WidgetDescriptor* descriptor) {
  std::vector<Property> rows;
  const auto group = [&](std::string name) {
    rows.push_back({std::move(name), Kind::Group, {}});
  };

  const auto add = [&](const char* name, Kind kind, std::string fallback = {}) {
    const auto entry = node.find(name);
    const bool specified = entry != node.end();
    if (specified) {
      fallback = entry->is_string() ? entry->get<std::string>() : entry->dump();
    }

    rows.push_back({name, kind, std::move(fallback), specified});
  };

  const auto flag = [&](const char* name, bool enabled = false) {
    add(name, Kind::Boolean, enabled ? trKey("true") : trKey("false"));
  };

  const auto capabilities = descriptor ? descriptor->capabilities : WidgetCapabilities{};
  if (type == "CheckBox" || capabilities.tristate) {
    group(type);
    flag(trKey("tristate"), node.value("checkState", "") == "partial");
    add(trKey("checkState"), Kind::CheckState, node.value("checked", false) ? trKey("checked") : trKey("unchecked"));
  }

  const auto caption = [&] {
    add(trKey("text"), Kind::Text);
    flag(trKey("translatable"));
  };

  const bool button = capabilities.clickable || type == "PushButton" || type == "RadioButton" || type == "CheckBox";
  const bool range = capabilities.numeric || type == "Slider" || type == "Dial" || type == "ProgressBar" || type == "SpinBox";
  const bool box = type == "VBox" || type == "HBox" || type == "Grid" || type == "GroupBox" || type == "HeaderedGroupBox";
  if (button) {
    group("AbstractButton");
    caption();
    add(trKey("horizontalTextAlignment"), Kind::Horizontal, type == "PushButton" ? "center" : "left");
    add(trKey("verticalTextAlignment"), Kind::Vertical, "center");
    flag(trKey("checked"), node.value("checkState", "unchecked") != "unchecked");
    add(trKey("action"), Kind::Text);
  } else if (range) {
    if (type == "Dial") {
      group("Dial");
      add(trKey("dialStyle"), Kind::DialStyle, "classic");
    }

    group(type == "Slider" || type == "Dial" ? "AbstractSlider" : type);
    add(trKey("min"), Kind::Number, "0");
    add(trKey("max"), Kind::Number, "100");
    add(trKey("value"), Kind::Number, node.contains("min") ? node.at("min").dump() : "0");
    if (type != "ProgressBar") {
      add(trKey("step"), Kind::Number, "1");
    }

    add(trKey("action"), Kind::Text);
  } else if (box) {
    group(type);
    if (type == "GroupBox" || type == "HeaderedGroupBox") {
      caption();
    }

    if (type == "HeaderedGroupBox") {
      flag(trKey("checked"));
    }

    if (type == "Grid") {
      add(trKey("columns"), Kind::Number, "1");
    }

    add(trKey("spacing"), Kind::Number, "6");
    add(trKey("padding"), Kind::Number, "8");
  } else if (type != "Canvas" && type != "Spring" && type != "Spacer") {
    if (type != "Widget") {
      group(type);
    }

    if (!descriptor || capabilities.text || node.contains("text")) {
      caption();
    }

    if (type == "Label") {
      add(trKey("buddy"), Kind::Text);
    }

    if (capabilities.placeholder || type == "LineEdit") {
      add(trKey("placeholder"), Kind::Text);
    }

    if (type == "MultiLineLabel" || type == "TextEdit" || node.contains("wordWrap")) {
      flag(trKey("wordWrap"), true);
    }

    if (type == "MultiLineLabel" || node.contains("scrollable")) {
      flag(trKey("scrollable"));
    }

    if (capabilities.readOnly || type == "LineEdit") {
      flag(trKey("readOnly"));
    }

    if (type != "Label" && (!descriptor || capabilities.text || capabilities.selection || node.contains("action"))) {
      add(trKey("action"), Kind::Text);
    }
  }

  group("Widget");
  add(trKey("id"), Kind::Text);
  flag(trKey("enabled"), true);
  flag(trKey("visible"), true);
  flag(trKey("developerOnly"));
  for (auto name : {trKey("x"), trKey("y"), trKey("width"), trKey("height")}) {
    add(name, Kind::Number);
  }

  const bool focusableText = type == "TextEdit" || (type == "MultiLineLabel" && node.value("scrollable", false));
  flag(trKey("tabStop"), button || focusableText || type == "LineEdit" || type == "Slider" || type == "Dial" || type == "SpinBox" || node.contains("tabIndex"));
  add(trKey("tabIndex"), Kind::Number);
  add(trKey("stretch"), Kind::Number, type == "Spring" ? "1" : "0");
  add(trKey("styleSheet"), Kind::Text);
  add(trKey("toolTip"), Kind::Text);
  if (range || (box && type != "GroupBox" && type != "HeaderedGroupBox") || type == "Canvas" || type == "Spring" || type == "Spacer") {
    flag(trKey("translatable"));
  }

  if (descriptor) {
    // These fields describe the loaded class. They must never become
    // instance overrides or be written back to the document.
    group(trKey("Capabilities"));
    const auto info = [&](const char* key, std::string value) {
      rows.push_back({key, Kind::Information, std::move(value)});
    };

    if (!descriptor->baseClass.empty()) {
      info(trKey("Base class"), descriptor->baseClass);
    }

    info(trKey("Custom rendering"), descriptor->customRendering ? trKey("Yes") : trKey("No"));
    const auto feature = [&](const char* key, bool available) {
      if (available) {
        info(key, trKey("Yes"));
      }
    };

    feature(trKey("Text"), capabilities.text);
    feature(trKey("Placeholder"), capabilities.placeholder);
    feature(trKey("Read-only mode"), capabilities.readOnly);
    feature(trKey("Click"), capabilities.clickable);
    feature(trKey("Checkable"), capabilities.checkable);
    feature(trKey("Three states"), capabilities.tristate);
    feature(trKey("Numeric range"), capabilities.numeric);
    feature(trKey("Single step"), capabilities.step);
    feature(trKey("Icon"), capabilities.icon);
    feature(trKey("Selection"), capabilities.selection);
    feature(trKey("Columns"), capabilities.columns);
    feature(trKey("Scrolling"), capabilities.scrolling);
    feature(trKey("Container"), capabilities.container);
  }

  return rows;
}

std::string typeName(const Json& node) {
  if (node.contains("type")) {
    return node.at("type").get<std::string>();
  }

  if (node.contains("text")) {
    return "Label";
  }

  const auto& children = node.contains("children") ? node.at("children") : node;
  return std::ranges::any_of(children,
                             [](const auto& child) {
                               return child.contains("x") || child.contains("y");
                             })
             ? "Canvas"
             : "VBox";
}

size_t advance(std::string_view text, size_t pos, bool right) {
  do {
    if (right && pos < text.size()) {
      ++pos;
    } else if (!right && pos) {
      --pos;
    } else {
      break;
    }
  } while (pos < text.size() && (static_cast<unsigned char>(text[pos]) & 0xc0) == 0x80);
  return pos;
}
} // namespace

struct LayoutProperties::Model {
  explicit Model(LayoutEditor& editor)
  : editor(editor)
  , languageChanged(translations().changed.connectScoped([this] {
    active = -1;
    for (auto& property : rows) {
      property.translateChoices();
    }
  })) {}

  LayoutEditor& editor;
  size_t knownTypes{};
  std::string source;
  std::string type;
  Path path;
  std::set<std::string> collapsed;
  std::vector<Property> rows;
  ScrollBar scroll;
  Rect area;
  Vec2 pointer{-1, -1};
  int editing = -1;
  std::string draft;
  size_t cursor{};
  bool selected{};
  bool error{};
  bool missingText{};
  int active = -1;
  ScopedConnection languageChanged;

  void finishChoice(Rect bounds) {
    if (active < 0 || rows[active].combo->isPopupVisible()) {
      return;
    }

    const int row = std::exchange(active, -1);
    const auto& property = rows[row];
    const auto key = choices(property.kind)[property.combo->currentIndex()];
    if (key == property.value) {
      return;
    }

    const bool success = change(row, false, key);
    sync(bounds, true);
    error = !success;
  }

  void arrange(Rect bounds) {
    area = bounds;
    area.y += ROW_HEIGHT;
    area.height = util::max(0.F, area.height - (2 * ROW_HEIGHT));
    scroll.setPageStep(area.height);
    scroll.setRange(0, (static_cast<float>(rows.size()) * ROW_HEIGHT) - area.height);
    scroll.setGeometry({area.right() - 14, area.y, 14, area.height});
    if (scroll.isVisible()) {
      area.width = util::max(0.f, area.width - 14);
    }
  }

  Rect row(int index) const {
    return {.x = area.x, .y = area.y + (ROW_HEIGHT * static_cast<float>(index)) - scroll.value(), .width = area.width, .height = ROW_HEIGHT};
  }

  void sync(Rect bounds, bool force = false) {
    const auto next = editor.selectedPath();
    auto& factory = editor.preview().factory();
    if (!force && next == path && editor.source() == source && knownTypes == factory.types().size()) {
      return;
    }

    knownTypes = factory.types().size();
    if (next != path) {
      scroll.setValue(0);
    }

    path = next;
    source = editor.source();
    editing = -1;
    error = false;
    missingText = false;
    active = -1;
    rows.clear();
    type.clear();
    if (editor.isValid() && !path.empty()) {
      auto document = Json::parse(source, nullptr, false);
      if (auto* node = selectedNode(document, path)) {
        if (node->is_string()) {
          *node = Json{{"text", *node}};
        }

        type = typeName(*node);
        bool hidden = false;
        auto* descriptor = factory.descriptor(type);
        auto base = node->is_object() ? node->value("baseClass", type) : type;
        if (descriptor && !node->contains("baseClass") && !factory.baseClass(type).empty()) {
          base = descriptor->baseClass;
        }

        if (!descriptor) {
          descriptor = factory.descriptor(base);
        }

        for (auto& property : describe(*node, base, descriptor)) {
          if (property.kind == Kind::Group) {
            hidden = collapsed.contains(property.key);
          }

          if (!hidden || property.kind == Kind::Group) {
            property.translateChoices();
            rows.push_back(std::move(property));
          }
        }
      }
    }

    arrange(bounds);
  }

  bool change(int index, bool reset = false, std::string_view choice = {}) {
    if (!reset && editing == index && draft == rows[index].value) {
      return true;
    }

    auto document = Json::parse(source, nullptr, false);
    auto* node = selectedNode(document, path);
    if (!node) {
      return false;
    }

    if (node->is_string()) {
      *node = Json{{"text", *node}};
    }

    if (node->is_array()) {
      *node = Json{{"children", *node}};
    }

    const auto& property = rows[index];
    const auto& key = property.key;
    if (reset) {
      if (key == "text" && !node->contains("type")) {
        (*node)["type"] = "Label";
      }

      node->erase(key);
    } else if (property.kind == Kind::Number) {
      const auto parsed = Json::parse(draft, nullptr, false);
      if (!parsed.is_number()) {
        return false;
      }

      (*node)[key] = parsed;
    } else if (property.kind == Kind::Boolean) {
      const bool enabled = property.value != "true";
      if (key == "translatable" && enabled && node->value("text", "").empty() && node->value("placeholder", "").empty() && node->value("toolTip", "").empty()) {
        missingText = true;
        return false;
      }

      if (key == "checked") {
        node->erase("checkState");
      }

      if (key == "tristate" && !enabled && node->value("checkState", "") == "partial") {
        (*node)["checkState"] = "checked";
      }

      if ((key == "translatable" || key == "developerOnly") && !enabled) {
        node->erase(key);
      } else {
        (*node)[key] = enabled;
      }
    } else if (property.combo) {
      if (property.kind == Kind::CheckState) {
        node->erase("checked");
        if (choice == "partial") {
          (*node)["tristate"] = true;
        }
      }

      if (property.kind == Kind::DialStyle && choice == "classic") {
        node->erase(key);
      } else {
        (*node)[key] = choice;
      }
    } else {
      (*node)[key] = draft;
    }

    return editor.replaceSelection(document.dump(2));
  }
};

LayoutProperties::LayoutProperties(LayoutEditor& editor)
: Widget(nullptr, "LayoutProperties")
, m_model(std::make_unique<Model>(editor)) {}

LayoutProperties::~LayoutProperties() = default;

void LayoutProperties::setGeometry(const Rect& rect) {
  Widget::setGeometry(rect);
  m_model->arrange(geometry());
}

Rect LayoutProperties::propertyRect(std::string_view key) {
  auto& m = *m_model;
  m.sync(geometry());
  for (size_t i = 0; i < m.rows.size(); ++i) {
    if (m.rows[i].key == key) {
      return m.row(int(i));
    }
  }

  return {};
}

bool LayoutProperties::isPopupVisible() const noexcept {
  const auto& m = *m_model;
  return m.active >= 0 && m.rows[m.active].combo->isPopupVisible();
}

void LayoutProperties::pollPopupEvents() {
  auto& m = *m_model;
  m.sync(geometry());
  if (!isPopupVisible()) {
    return;
  }

  m.rows[m.active].combo->pollPopupEvents();
  m.finishChoice(geometry());
}

bool LayoutProperties::handleEvent(const render::InputEvent& event) {
  using enum render::InputEventType;
  if (!isVisible() || !isEnabled()) {
    return false;
  }

  auto& m = *m_model;
  const auto bounds = geometry();
  m.sync(bounds);
  if (isPopupVisible()) {
    const bool consumed = m.rows[m.active].combo->handlePopupEvent(event);
    m.finishChoice(bounds);
    return consumed;
  }

  if (m.active >= 0 && (event.type == KeyEscape || event.type == FocusLost || event.type == MouseDown)) {
    m.active = -1;
  }

  const Vec2 point{event.x, event.y};
  if (event.type == MouseMove || event.type == MouseDown || event.type == MouseUp) {
    m.pointer = point;
  }

  if (event.type == MouseLeave || event.type == FocusLost) {
    m.pointer = {-1, -1};
  }

  if (event.type == MouseUp || event.type == FocusLost || event.type == MouseLeave) {
    m.scroll.setPressed(false);
  }

  const auto commit = [&](int index, bool reset = false) {
    if (!m.change(index, reset)) {
      m.error = !m.missingText;
      return false;
    }

    m.sync(bounds, true);
    return true;
  };

  if (event.type == FocusLost || (event.type == MouseDown && !bounds.contains(point))) {
    if (m.editing >= 0 && !commit(m.editing)) {
      m.editing = -1;
    }

    setFocused(false);
    return false;
  }

  if (event.type == MouseMove) {
    m.scroll.setHovered(m.scroll.geometry().contains(point));
    if (m.scroll.isPressed() && event.leftButtonHeld != false) {
      m.scroll.setValueFromPoint(point);
    }

    return bounds.contains(point);
  }

  if (event.type == MouseWheel && bounds.contains(m.pointer)) {
    m.scroll.setValue(m.scroll.value() - (event.y * ROW_HEIGHT * 2));
    return true;
  }

  if (event.type == MouseDown && bounds.contains(point)) {
    if (event.button != 1) {
      return true;
    }

    setFocused(true);
    if (m.scroll.isVisible() && m.scroll.geometry().contains(point)) {
      m.scroll.setPressed(true);
      m.scroll.setValueFromPoint(point);
      return true;
    }

    if (!m.area.contains(point)) {
      return true;
    }

    const int index = static_cast<int>((point.y - m.area.y + m.scroll.value()) / ROW_HEIGHT);
    if (m.editing >= 0 && m.editing != index && !commit(m.editing)) {
      return true;
    }

    if (index >= int(m.rows.size())) {
      return true;
    }

    const auto& property = m.rows[index];
    m.error = false;
    m.missingText = false;
    if (property.kind == Kind::Information) {
      return true;
    }

    if (property.kind == Kind::Group) {
      if (!m.collapsed.erase(property.key)) {
        m.collapsed.insert(property.key);
      }

      m.sync(bounds, true);
    } else if (point.x >= m.area.right() - RESET_WIDTH && (property.specified || property.combo)) {
      if (property.specified) {
        commit(index, true);
      }
    } else if (property.combo) {
      m.active = index;
    } else if (property.kind == Kind::Boolean) {
      commit(index);
    } else {
      m.editing = index;
      m.draft = property.value;
      m.cursor = m.draft.size();
      m.selected = true;
    }

    return true;
  }

  if (m.editing < 0) {
    return false;
  }

  if (event.type == KeyEscape) {
    m.editing = -1;
    m.error = false;
    return true;
  }

  if (event.type == KeyEnter || event.type == KeyTab) {
    commit(m.editing);
    return true;
  }

  auto& text = m.draft;
  auto& cursor = m.cursor;
  if (event.type == KeySelectAll) {
    m.selected = true;
    cursor = text.size();
    return true;
  }

  if (event.type == TextInput || event.type == KeyBackspace || event.type == KeyDelete) {
    if (m.selected) {
      text.clear();
      cursor = 0;
    } else if (event.type == KeyBackspace) {
      const auto prev = advance(text, cursor, false);
      text.erase(prev, cursor - prev);
      cursor = prev;
    } else if (event.type == KeyDelete) {
      text.erase(cursor, advance(text, cursor, true) - cursor);
    }

    if (event.type == TextInput) {
      text.insert(cursor, event.text);
      cursor += event.text.size();
    }
  } else if (event.type == KeyLeft || event.type == KeyRight) {
    cursor = advance(text, cursor, event.type == KeyRight);
  } else if (event.type == KeyHome || event.type == KeyEnd) {
    cursor = event.type == KeyHome ? 0 : text.size();
  } else if ((event.type == KeyUp || event.type == KeyDown) && m.rows[m.editing].kind == Kind::Number) {
    const auto value = Json::parse(text, nullptr, false);
    const auto n = value.is_number() ? value.get<double>() : 0.;
    text = std::format("{}", n + (event.type == KeyUp ? 1 : -1) * (event.shift ? 10 : 1));
    cursor = text.size();
  } else {
    return event.type == KeySpace || event.type == KeyUp || event.type == KeyDown;
  }

  m.error = false;
  m.selected = false;
  return true;
}

void LayoutProperties::render(render::Renderer& renderer, const Theme& theme) {
  if (!isVisible()) {
    return;
  }

  auto& m = *m_model;
  const auto bounds = geometry();
  m.sync(bounds);
  const auto& p = theme.palette;
  renderer.pushClipRect(bounds);
  renderer.drawRectFilled(bounds, p.base);
  if (m.rows.empty()) {
    renderer.drawText({bounds.x + 10, bounds.y + 10}, m.editor.isValid() ? tr("Select a widget in Design mode") : tr("Fix the layout JSON to edit properties"), p.textSecondary);
    renderer.popClipRect();
    return;
  }

  const auto area = m.area;
  const float split = area.x + area.width * .46f;
  renderer.drawRectFilled({.x = bounds.x, .y = bounds.y, .width = bounds.width, .height = ROW_HEIGHT}, p.surface);
  renderer.pushClipRect({.x = bounds.x, .y = bounds.y, .width = split - bounds.x, .height = ROW_HEIGHT});
  renderer.drawText({bounds.x + 8, bounds.y + 3}, m.type, p.textPrimary);
  renderer.popClipRect();
  renderer.drawText({split + 6, bounds.y + 3}, tr("Value"), p.textSecondary);
  renderer.pushClipRect(area);
  for (int i = 0; i < int(m.rows.size()); ++i) {
    const auto rect = m.row(i);
    if (rect.bottom() <= area.y || rect.y >= area.bottom()) {
      continue;
    }

    const auto& property = m.rows[i];
    const bool hover = rect.contains(m.pointer);
    if (property.kind == Kind::Group) {
      renderer.drawRectFilled(rect, hover ? p.surfaceActive : p.surfaceHover);
      const bool collapsed = m.collapsed.contains(property.key);
      const Vec2 center{rect.x + 12, rect.y + 12};
      for (float s : {-4.f, 4.f}) {
        renderer.drawLine(center + (collapsed ? Vec2{2, 0} : Vec2{0, 2}), center + (collapsed ? Vec2{-2, s} : Vec2{s, -2}), p.textPrimary);
      }

      renderer.drawText({rect.x + 24, rect.y + 3}, property.key == "Capabilities" ? tr(property.key) : property.key, p.textPrimary);
      continue;
    }

    if (hover) {
      renderer.drawRectFilled(rect, p.surfaceHover);
    }

    renderer.drawLine({split, rect.y}, {split, rect.bottom()}, p.border, 1);
    renderer.pushClipRect({.x = rect.x, .y = rect.y, .width = split - rect.x, .height = ROW_HEIGHT});
    const auto name = property.kind == Kind::Horizontal ? tr("Horizontal") : property.kind == Kind::Vertical ? tr("Vertical") : tr(property.key);
    renderer.drawText({rect.x + 9, rect.y + 3}, name, property.specified ? p.textPrimary : p.textSecondary);
    renderer.popClipRect();
    const Rect field{.x = split, .y = rect.y, .width = util::max(0.F, rect.right() - split - RESET_WIDTH), .height = ROW_HEIGHT};
    const bool editing = i == m.editing;
    if (editing) {
      renderer.drawRect(field, m.selected ? p.surfaceActive : p.base, m.error ? p.danger : p.accent, 2);
    }

    renderer.pushClipRect(field);
    float x = split + 6;
    if (property.kind == Kind::Boolean) {
      const bool on = property.value == "true";
      renderer.drawRect({x, rect.y + 6, 13, 13}, on ? p.accent : p.base, on ? p.accent : p.border, 3);
      if (on) {
        renderer.drawLine({x + 3, rect.y + 12}, {x + 6, rect.y + 15}, p.base, 2);
        renderer.drawLine({x + 6, rect.y + 15}, {x + 10, rect.y + 9}, p.base, 2);
      }

      x += 19;
    }

    const auto& value = editing ? m.draft : property.value;
    if (editing) {
      const float width = renderer.measureText(std::string_view(value).substr(0, m.cursor)).width;
      x -= util::max(0.f, x + width - field.right() + 5);
      renderer.drawLine({x + width, rect.y + 4}, {x + width, rect.bottom() - 4}, p.accent, 1);
    }

    const auto color = editing || property.specified ? p.textPrimary : p.textSecondary;
    if (property.combo) {
      auto& combo = *property.combo;
      combo.setGeometry(field.inset({2, 1, 2, 1}));
      combo.setHovered(hover && field.contains(m.pointer));
      if (m.active == i && !combo.isPopupVisible()) {
        combo.showPopup(renderer);
      }

      combo.render(renderer, theme);
    } else if (value.empty() && !editing) {
      renderer.drawText({x, rect.y + 3}, property.kind == Kind::Number ? tr("Auto") : tr("Empty"), color);
    } else if (property.kind == Kind::Boolean || (property.kind == Kind::Information && property.key != "Base class")) {
      renderer.drawText({x, rect.y + 3}, tr(value), color);
    } else {
      renderer.drawText({x, rect.y + 3}, value, color);
    }

    renderer.popClipRect();
    if (property.specified || property.combo) {
      const bool active = property.specified && hover && m.pointer.x >= field.right();
      const Rect reset{.x = field.right() + 1, .y = rect.y + 2, .width = RESET_WIDTH - 2, .height = ROW_HEIGHT - 4};
      if (active) {
        renderer.drawRectFilled(reset, p.surfaceActive, 4);
      }

      const auto c = !property.specified ? p.textDisabled : active ? p.accent : p.textSecondary;
      const auto center = util::rectCenter(reset);
      const auto arrow = center + Vec2{-6, -3};
      const auto tail = center + Vec2{1, -3};
      renderer.drawLine(arrow, tail, c, 1.6f);
      renderer.drawBezier(tail, center + Vec2{8, -3}, center + Vec2{8, 5}, center + Vec2{1, 5}, c, 1.6f);
      renderer.drawLine(center + Vec2{1, 5}, center + Vec2{-3, 5}, c, 1.6f);
      for (float dy : {-3.5f, 3.5f}) {
        renderer.drawLine(arrow, arrow + Vec2{4, dy}, c, 1.6f);
      }
    }
  }

  renderer.popClipRect();
  m.scroll.render(renderer, theme);
  if (m.missingText) {
    renderer.drawText({bounds.x + 8, bounds.bottom() - 22}, tr("No text to translate"), p.warning);
    renderer.popClipRect();
    return;
  }

  const auto hint = m.error ? tr("Invalid value") : m.editing >= 0 ? tr("Enter to apply · Esc to cancel") : tr("Click a value · Arrow to reset");
  renderer.drawText({bounds.x + 8, bounds.bottom() - 22}, hint, m.error ? p.danger : p.textSecondary);
  renderer.popClipRect();
  if (isPopupVisible()) {
    m.rows[m.active].combo->renderPopup(renderer, theme);
  }
}
} // namespace glacier
