#include "glacier/widgets/containers/JsonLayout.hpp"

#include "glacier/layout/HBoxLayout.hpp"
#include "glacier/layout/VBoxLayout.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/buttons/RadioButton.hpp"
#include "glacier/widgets/containers/GroupBox.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/display/ProgressBar.hpp"
#include "glacier/widgets/input/Dial.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/Slider.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <nlohmann/json.hpp>
#include <unordered_set>

namespace glacier {
namespace {
using Json = nlohmann::json;

class CanvasLayout final : public Layout {
public:
  explicit CanvasLayout(Widget* owner)
  : Layout(owner) {
    setMargins({});
  }

  void addWidget(Widget* widget) override { addWidget(widget, {}); }

  void addWidget(Widget* widget, Vec2 offset) {
    m_items.push_back({widget, offset});
    invalidate();
  }

  [[nodiscard]] Size sizeHint() const override {
    Size result{};
    for (const auto& item : m_items) {
      const auto rect = item.bounds();
      result = result.expandedTo({rect.right(), rect.bottom()});
    }
    return result;
  }

  void setGeometry(const Rect& bounds) override {
    for (const auto& item : m_items) {
      auto rect = item.bounds();
      rect.x += bounds.x;
      rect.y += bounds.y;
      item.widget->setGeometry(rect);
    }
    markClean();
  }

private:
  struct Item {
    Widget* widget;
    Vec2 offset;

    [[nodiscard]] Rect bounds() const {
      const auto size = widget->sizeHint().expandedTo(widget->minimumSize()).boundedTo(widget->maximumSize());
      return {offset.x, offset.y, size.width, size.height};
    }
  };
  std::vector<Item> m_items;
};

bool positioned(const Json& node) { return node.contains("x") || node.contains("y"); }

bool validProperty(std::string_view name, const Json& value) {
  if (name == "type" || name == "id" || name == "action" || name == "text" || name == "placeholder" || name == "styleSheet")
    return value.is_string();
  if (name == "visible" || name == "enabled" || name == "checked" || name == "readOnly")
    return value.is_boolean();
  if (name == "children")
    return value.is_array();
  if (name == "x" || name == "y")
    return value.is_number() && value >= -100000 && value <= 100000;
  if (name == "stretch")
    return value.is_number_integer() && value >= 0 && value <= 10000;
  if (name == "padding" || name == "spacing" || name == "width" || name == "height")
    return value.is_number() && value >= 0 && value <= 100000;
  if (name == "min" || name == "max" || name == "step" || name == "value")
    return value.is_number() && std::isfinite(value.get<float>());
  return false;
}

class Builder {
public:
  explicit Builder(DiagnosticBag& diagnostics)
  : m_diagnostics(diagnostics) {}

  Widget* add(Widget& parent, const Json& node, std::string_view path, unsigned depth = 0) {
    if (depth > 32 || ++m_count > 4096) {
      m_diagnostics.error("{} exceeds the layout depth or widget limit", path);
      return nullptr;
    }
    if (node.is_string())
      return parent.emplaceChild<Label>(node.get<std::string>());
    if (!node.is_array() && !node.is_object()) {
      m_diagnostics.error("{} must be a widget, a layout or a label", path);
      return nullptr;
    }

    const auto& properties = node.is_array() ? m_defaults : node;
    for (const auto& [key, value] : properties.items()) {
      if (!validProperty(key, value)) {
        m_diagnostics.error("Unknown or invalid property {}.{}", path, key);
        return nullptr;
      }
    }
    const auto id = properties.value("id", "");
    if (!id.empty() && !m_ids.insert(id).second) {
      m_diagnostics.error("{} reuses widget id '{}'", path, id);
      return nullptr;
    }
    const auto& children = node.is_array() ? node : properties.contains("children") ? properties["children"] : m_empty;
    auto type = properties.value("type", "");
    if (type.empty()) {
      if (properties.contains("text"))
        type = "Label";
      else
        type = std::ranges::any_of(children, positioned) ? "Canvas" : "VBox";
    }
    const auto text = properties.value("text", "");
    Widget* widget = nullptr;
    if (type == "Canvas" || type == "VBox" || type == "HBox" || type == "GroupBox") {
      widget = type == "GroupBox" ? parent.emplaceChild<GroupBox>(text) : parent.emplaceChild<Widget>();
      CanvasLayout* canvas = nullptr;
      BoxLayout* box = nullptr;
      if (type == "Canvas" || (type == "GroupBox" && std::ranges::any_of(children, positioned))) {
        canvas = widget->setLayout<CanvasLayout>();
      } else {
        if (type == "HBox")
          box = widget->setLayout<HBoxLayout>();
        else
          box = widget->setLayout<VBoxLayout>();
        box->setSpacing(properties.value("spacing", box->spacing()));
        box->setMargins(Margins::uniform(properties.value("padding", box->margins().left)));
      }
      for (size_t i = 0; i < children.size(); ++i) {
        const auto& child = children[i];
        auto* item = add(*widget, child, std::format("{}{}[{}]", path, node.is_array() ? "" : ".children", i), depth + 1);
        if (!item)
          return nullptr;
        const auto& props = child.is_object() ? child : m_defaults;
        if (canvas)
          canvas->addWidget(item, {props.value("x", 0.f), props.value("y", 0.f)});
        else
          box->addWidget(item, props.value("stretch", 0));
      }
    } else if (properties.contains("children")) {
      m_diagnostics.error("{} cannot contain children of type {}", path, type);
      return nullptr;
    } else if (type == "Spacer") {
      widget = parent.emplaceChild<Widget>();
      widget->setSizePolicy(SizePolicy::Expanding, SizePolicy::Expanding);
    } else if (type == "Label") {
      widget = parent.emplaceChild<Label>(text);
    } else if (type == "PushButton" || type == "CheckBox" || type == "RadioButton") {
      AbstractButton* button = nullptr;
      if (type == "PushButton") {
        button = parent.emplaceChild<PushButton>(text);
        button->setCheckable(properties.contains("checked"));
      } else if (type == "CheckBox") {
        button = parent.emplaceChild<CheckBox>(text);
      } else {
        button = parent.emplaceChild<RadioButton>(text);
      }
      button->setChecked(properties.value("checked", false));
      widget = button;
    } else if (type == "LineEdit") {
      auto* field = parent.emplaceChild<LineEdit>(text);
      field->setPlaceholderText(properties.value("placeholder", ""));
      field->setReadOnly(properties.value("readOnly", false));
      widget = field;
    } else if (type == "Slider" || type == "Dial" || type == "ProgressBar") {
      const float low = properties.value("min", 0.f), high = properties.value("max", 100.f);
      const float value = properties.value("value", low), step = properties.value("step", 1.f);
      if (low > high || !std::isfinite(high - low) || value < low || value > high || step <= 0) {
        m_diagnostics.error("{} has an invalid range, value or step", path);
        return nullptr;
      }
      if (type == "ProgressBar") {
        widget = parent.emplaceChild<ProgressBar>(low, high, value);
      } else {
        AbstractSlider* slider = nullptr;
        if (type == "Dial")
          slider = parent.emplaceChild<Dial>();
        else
          slider = parent.emplaceChild<Slider>();
        slider->setRange(low, high);
        slider->setValue(value);
        slider->setSingleStep(step);
        widget = slider;
      }
    } else {
      m_diagnostics.error("{} has unknown widget type '{}'", path, type);
      return nullptr;
    }

    widget->setObjectName(id);
    widget->setEnabled(properties.value("enabled", true));
    widget->setVisible(properties.value("visible", true));
    if (properties.contains("width"))
      widget->setFixedWidth(properties["width"].get<float>());
    if (properties.contains("height"))
      widget->setFixedHeight(properties["height"].get<float>());
    if (properties.contains("styleSheet") && !widget->setStyleSheet(properties["styleSheet"].get_ref<const std::string&>())) {
      m_diagnostics.error("{} has an invalid style sheet", path);
      return nullptr;
    }
    controls.emplace_back(widget, properties.value("action", ""));
    return widget;
  }

  std::vector<std::pair<Widget*, std::string>> controls;

private:
  DiagnosticBag& m_diagnostics;
  std::unordered_set<std::string> m_ids;
  const Json m_defaults = Json::object();
  const Json m_empty = Json::array();
  size_t m_count = 0;
};

std::string controlValue(const Widget& control) {
  if (auto* field = dynamic_cast<const LineEdit*>(&control))
    return std::string(field->text());
  if (auto* label = dynamic_cast<const Label*>(&control))
    return std::string(label->text());
  if (auto* button = dynamic_cast<const AbstractButton*>(&control)) {
    if (button->isCheckable())
      return button->isChecked() ? "true" : "false";
    return std::string(button->text());
  }
  if (auto* slider = dynamic_cast<const AbstractSlider*>(&control))
    return std::format("{}", slider->value());
  if (auto* bar = dynamic_cast<const ProgressBar*>(&control))
    return std::format("{}", bar->value());
  return {};
}
} // namespace

bool JsonLayout::load(std::string_view json, DiagnosticBag& diagnostics) {
  const auto document = Json::parse(json, nullptr, false);
  if (document.is_discarded()) {
    diagnostics.error("Invalid layout JSON");
    return false;
  }

  Widget staging;
  Builder builder(diagnostics);
  auto* root = builder.add(staging, document, "$");
  if (!root)
    return false;

  m_pressed = nullptr;
  auto previous = takeChild(m_root);
  m_root = root;
  adoptChild(staging.takeChild(root));
  for (auto& [control, name] : builder.controls)
    bind(*control, std::move(name));
  root->setGeometry(contentsRect());
  updateGeometry();
  return true;
}

void JsonLayout::bind(Widget& control, std::string name) {
  const auto send = [this, &control, name = std::move(name)](std::string_view fallback) {
    if (m_pending)
      m_pending->push_back({std::string(control.objectName()), name.empty() ? std::string(fallback) : name, controlValue(control)});
  };
  if (auto* button = dynamic_cast<AbstractButton*>(&control)) {
    if (button->isCheckable())
      button->toggled.connect([send](bool) { send("toggled"); });
    else
      button->clicked.connect([send] { send("clicked"); });
  } else if (auto* field = dynamic_cast<LineEdit*>(&control)) {
    field->textChanged.connect([send](std::string_view) { send("textChanged"); });
  } else if (auto* slider = dynamic_cast<AbstractSlider*>(&control)) {
    slider->valueChanged.connect([send](float) { send("valueChanged"); });
  }
}

Widget* JsonLayout::widget(std::string_view id) const { return id.empty() ? nullptr : dynamic_cast<Widget*>(findChild(id)); }

bool JsonLayout::isCanvas() const noexcept { return m_root && dynamic_cast<CanvasLayout*>(m_root->layout()); }

int JsonLayout::childCount() const noexcept {
  if (!m_root)
    return 0;
  return m_root->layout() ? static_cast<int>(m_root->children().size()) : 1;
}

Widget* JsonLayout::childAt(int index) const noexcept {
  if (index < 0 || index >= childCount())
    return nullptr;
  return m_root->layout() ? dynamic_cast<Widget*>(m_root->children()[index].get()) : m_root;
}

int JsonLayout::indexAt(Vec2 point) const noexcept {
  if (!m_root || !isVisible() || !m_root->isVisible() || !contentsRect().contains(point))
    return -1;
  for (int i = childCount() - 1; i >= 0; --i) {
    auto* item = childAt(i);
    if (item && item->isVisible() && item->geometry().contains(point))
      return i;
  }
  return -1;
}

Widget* JsonLayout::widgetAt(Vec2 point) const noexcept {
  auto* hit = childAt(indexAt(point));
  while (hit) {
    const auto& nodes = hit->children();
    auto child = std::find_if(nodes.rbegin(), nodes.rend(), [&](const auto& node) {
      const auto* widget = dynamic_cast<const Widget*>(node.get());
      return widget && widget->isVisible() && widget->geometry().contains(point);
    });
    if (child == nodes.rend())
      break;
    hit = static_cast<Widget*>(child->get());
  }
  return hit;
}

std::string JsonLayout::value(std::string_view id) const {
  const auto* control = widget(id);
  return control ? controlValue(*control) : std::string{};
}

bool JsonLayout::setValue(std::string_view id, std::string_view value) {
  auto* control = widget(id);
  if (auto* field = dynamic_cast<LineEdit*>(control)) {
    field->setText(std::string(value));
  } else if (auto* label = dynamic_cast<Label*>(control)) {
    label->setText(std::string(value));
  } else if (auto* button = dynamic_cast<AbstractButton*>(control)) {
    if (!button->isCheckable())
      button->setText(std::string(value));
    else if (value == "true" || value == "false")
      button->setChecked(value == "true");
    else
      return false;
  } else {
    if (value.empty())
      return false;
    float number{};
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), number);
    if (error != std::errc{} || end != value.data() + value.size() || !std::isfinite(number))
      return false;
    if (auto* slider = dynamic_cast<AbstractSlider*>(control))
      slider->setValue(number);
    else if (auto* bar = dynamic_cast<ProgressBar*>(control))
      bar->setValue(number);
    else
      return false;
  }
  return true;
}

void JsonLayout::setGeometry(const Rect& rect) {
  Widget::setGeometry(rect);
  if (m_root)
    m_root->setGeometry(contentsRect());
}

Size JsonLayout::sizeHint() const { return m_root ? m_root->sizeHint() : Widget::sizeHint(); }

Size JsonLayout::minimumSizeHint() const { return m_root ? m_root->minimumSizeHint() : Widget::minimumSizeHint(); }

void JsonLayout::render(render::Renderer& renderer, const Theme& theme) {
  if (!m_root || !isVisible())
    return;
  updateLayout();
  renderer.pushClipRect(contentsRect());
  Widget::render(renderer, theme);
  renderer.popClipRect();
}

bool JsonLayout::handleEvent(const render::InputEvent& event) {
  if (!m_root || m_pending)
    return false;

  // Dispatch actions once the native controls have finished updating. Plugins
  // can rebuild the form from an action without destroying the sender mid-click.
  std::vector<JsonLayoutEvent> pending;
  const auto tree = m_root->objectId();
  m_pending = &pending;
  const bool handled = dispatch(event);
  m_pending = nullptr;
  for (const auto& message : pending) {
    action.emit(message);
    if (m_root->objectId() != tree)
      break;
  }
  return handled;
}

bool JsonLayout::dispatch(const render::InputEvent& event) {
  using enum render::InputEventType;
  const auto key = event.type;
  FocusChain focus(*this);
  if (key == FocusLost || key == KeyEscape || !isVisible() || !isEnabled()) {
    if (m_pressed)
      m_pressed->setPressed(false);
    m_pressed = nullptr;
    if (auto* active = focus.current())
      active->setFocused(false);
    return false;
  }
  const Vec2 point{event.x, event.y};
  if (key == MouseMove || key == MouseLeave) {
    const auto clearHover = [&](auto&& visit, Widget& item) -> void {
      item.setHovered(false);
      for (const auto& child : item.children())
        if (auto* widget = dynamic_cast<Widget*>(child.get()))
          visit(visit, *widget);
    };
    clearHover(clearHover, *this);
    if (key == MouseMove) {
      for (auto* hit = widgetAt(point); hit && hit != this; hit = hit->parentWidget())
        hit->setHovered(hit->isEnabled());
      setHovered(contentsRect().contains(point));
    }
    if (key == MouseMove && m_pressed) {
      if (event.leftButtonHeld == false) {
        m_pressed->setPressed(false);
        m_pressed = nullptr;
      } else if (auto* slider = dynamic_cast<AbstractSlider*>(m_pressed)) {
        slider->setValueFromPoint(point);
      }
      return true;
    }
    return false;
  }
  if (key == MouseDown) {
    if (event.button != 1)
      return false;
    if (!contentsRect().contains(point)) {
      if (auto* active = focus.current())
        active->setFocused(false);
      return false;
    }
    focus.handleEvent(event);
    m_pressed = focus.current();
    if (!m_pressed)
      return false;
    if (m_pressed != widgetAt(point)) {
      m_pressed->setFocused(false);
      m_pressed = nullptr;
      return false;
    }
    m_pressed->setPressed(true);
    if (auto* slider = dynamic_cast<AbstractSlider*>(m_pressed))
      slider->setValueFromPoint(point);
    return true;
  }
  if (key == MouseUp && event.button == 1 && m_pressed) {
    auto* control = std::exchange(m_pressed, nullptr);
    control->setPressed(false);
    if (control != focus.current())
      return true;
    if (auto* button = dynamic_cast<AbstractButton*>(control); button && widgetAt(point) == button)
      button->click();
    else if (auto* slider = dynamic_cast<AbstractSlider*>(control))
      slider->setValueFromPoint(point);
    return true;
  }
  if (focus.handleEvent(event))
    return true;

  auto* field = dynamic_cast<LineEdit*>(focus.current());
  if (!field || field->isReadOnly())
    return false;
  auto text = std::string(field->text());
  if (key == TextInput) {
    text += event.text;
  } else if (key == KeyBackspace && !text.empty()) {
    auto pos = text.size() - 1;
    while (pos && (static_cast<unsigned char>(text[pos]) & 0xc0) == 0x80)
      --pos;
    text.resize(pos);
  } else {
    return false;
  }
  field->setText(std::move(text));
  return true;
}

} // namespace glacier
