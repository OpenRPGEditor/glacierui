#include "glacier/widgets/containers/JsonLayout.hpp"
#include "widgets/containers/LayoutSelectionPriv.hpp"

#include "glacier/core/Application.hpp"
#include "glacier/core/Device.hpp"
#include "glacier/core/DiagnosticBag.hpp"
#include "glacier/core/Object.hpp"
#include "glacier/core/Resource.hpp"
#include "glacier/core/String.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/layout/BoxLayout.hpp"
#include "glacier/layout/GridLayout.hpp"
#include "glacier/layout/HBoxLayout.hpp"
#include "glacier/layout/VBoxLayout.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/buttons/RadioButton.hpp"
#include "glacier/widgets/containers/GroupBox.hpp"
#include "glacier/widgets/containers/HeaderedGroupBox.hpp"
#include "glacier/widgets/containers/LayoutDefinition.hpp"
#include "glacier/widgets/containers/ScrollArea.hpp"
#include "glacier/widgets/containers/Splitter.hpp"
#include "glacier/widgets/containers/TabWidget.hpp"
#include "glacier/widgets/containers/Viewport.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/display/MultiLineLabel.hpp"
#include "glacier/widgets/display/ProgressBar.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include "glacier/widgets/input/Dial.hpp"
#include "glacier/widgets/input/DoubleSpinBox.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/ScriptEditor.hpp"
#include "glacier/widgets/input/ScrollBar.hpp"
#include "glacier/widgets/input/Slider.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#include "glacier/widgets/input/TextEdit.hpp"
#include "glacier/widgets/views/DiffView.hpp"
#include "glacier/widgets/views/ListWidget.hpp"
#include "glacier/widgets/views/TableView.hpp"
#include "glacier/widgets/views/TreeView.hpp"
#include "layout/SpringLayout.hpp"
#include "LayoutDecoder.hpp"
#include "LayoutTextPriv.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <deque>
#include <filesystem>
#include <format>
#include <memory>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <span>
#include <system_error>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace glacier {
WidgetFactory::WidgetFactory() {
  registerType<Label>("Label", "Display");
  registerType<PushButton>("PushButton", "Buttons");
  registerType<CheckBox>("CheckBox", "Buttons");
  registerType<RadioButton>("RadioButton", "Buttons");
  registerType<MultiLineLabel>("MultiLineLabel", "Display");
  registerType<TextEdit>("TextEdit", "Input");
  registerType<LineEdit>("LineEdit", "Input");
  registerType<Slider>("Slider", "Input");
  registerType<SpinBox>("SpinBox", "Input");
  registerType<DoubleSpinBox>("DoubleSpinBox", "Input");
  registerType<Dial>("Dial", "Input");
  registerType<ProgressBar>("ProgressBar", "Display");
  registerType<Spring>("Spring", "Layout");
  registerType(
      "Spacer",
      [](Widget& parent, const Properties&) {
        auto* spacer = parent.emplaceChild<Widget>();
        spacer->setSizePolicy(SizePolicy::Expanding, SizePolicy::Expanding);
        return describe(*spacer);
      },
      "Layout");
  registerType<Widget>("Widget", "Containers");
  registerType<HeaderedGroupBox>("HeaderedGroupBox", "Containers");
  registerType<TabWidget>("TabWidget", "Containers");
  registerType<ComboBox>("ComboBox", "Input");
  registerType<ScriptEditor>("ScriptEditor", "Input");
  registerType<ListWidget>("ListWidget", "Views");
  registerType<TableView>("TableView", "Views");
  registerType<TreeView>("TreeView", "Views");
  registerType<DiffView>("DiffView", "Views");
  registerType<GroupBox>("GroupBox", "Containers");
  registerType<Viewport>("Viewport", "Containers");
  registerType<ScrollArea>("ScrollArea", "Containers");
  registerType<Splitter>("Splitter", "Containers");
  registerType<ScrollBar>("ScrollBar", "Input");
  // Base types contribute inherited properties without exposing unusable
  // constructor entries in the palette.
  m_creators["AbstractButton"].info = {"AbstractButton", "Buttons", "Widget", capabilities<AbstractButton>()};
  m_creators["AbstractSlider"].info = {"AbstractSlider", "Input", "Widget", capabilities<AbstractSlider>()};
  finishBuiltins();
}

const WidgetDescriptor* WidgetFactory::descriptor(std::string_view name) const {
  auto entry = m_creators.find(std::string(name));
  return entry == m_creators.end() ? nullptr : &entry->second.info;
}

size_t WidgetFactory::importNative(const WidgetFactory& source) {
  if (this == &source) {
    return 0;
  }

  size_t imported = 0;
  for (const auto& entry : source.types()) {
    auto it = source.m_creators.find(entry.name);
    if (it != source.m_creators.end() && it->second.install && !m_creators.contains(entry.name)) {
      imported += it->second.install(*this);
    }
  }

  return imported;
}

namespace {
using Json = nlohmann::ordered_json;

class CanvasLayout final : public Layout {
public:
  explicit CanvasLayout(Widget* owner)
  : Layout(owner) {
    setMargins({});
  }

  void addWidget(Widget* widget) override {
    addWidget(widget, {});
  }

  void addWidget(Widget* widget, Vec2 offset) {
    m_hasSpring |= dynamic_cast<Spring*>(widget) != nullptr;
    m_items.push_back({widget, offset});
    invalidate();
  }

  bool moveWidget(Widget& widget, Vec2 offset) {
    const auto item = std::ranges::find(m_items, &widget, &Item::widget);
    if (item == m_items.end()) {
      return false;
    }

    item->offset = offset;
    invalidate();
    return true;
  }

  [[nodiscard]] Size sizeHint() const override {
    Size result{};
    // Measure with springs collapsed. Authored coordinates on a flexible
    // row must not force scrollbars when its controls still fit.
    arrange({}, [&](Widget& widget, Rect rect, bool) {
      if (!m_hasSpring || widget.isVisible()) {
        result = result.expandedTo({rect.right(), rect.bottom()});
      }
    });

    return result;
  }

  void setGeometry(const Rect& bounds) override {
    arrange(bounds, [&](Widget& widget, Rect rect, bool horizontal) {
      widget.setGeometry(rect);
      if (m_hasSpring) {
        if (auto* spring = dynamic_cast<Spring*>(&widget)) {
          spring->setHorizontal(horizontal);
        }
      }
    });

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

  template <class Visitor>
  void arrange(Rect bounds, Visitor visitor) const {
    std::vector<detail::Placement> placements;
    if (m_hasSpring) {
      placements.reserve(m_items.size());
    }

    for (const auto& item : m_items) {
      auto r = item.bounds();
      r.x += bounds.x;
      r.y += bounds.y;
      if (!m_hasSpring) {
        visitor(*item.widget, r, false);
      } else {
        auto* spring = dynamic_cast<Spring*>(item.widget);
        if (spring && !r.width && !r.height) {
          r.width = r.height = 16;
        }

        placements.push_back({item.widget, r, spring, r.width >= r.height});
      }
    }

    if (m_hasSpring) {
      detail::arrangeSprings(placements, bounds);
      for (auto& item : placements) {
        visitor(*item.widget, item.rect, item.horizontal);
      }
    }
  }

  bool m_hasSpring{};
  std::vector<Item> m_items;
};

bool positioned(const LayoutNode& node) {
  return node.x || node.y;
}

struct Placement {
  CanvasLayout* canvas{};
  GridLayout* grid{};
  BoxLayout* box{};
  int columns;

  Placement(Widget& widget, const LayoutNode& node, std::string_view type)
  : columns(node.columns.value_or(1)) {
    if (type == "Canvas" || ((type == "GroupBox" || type == "HeaderedGroupBox") && std::ranges::any_of(node.children, positioned))) {
      canvas = widget.setLayout<CanvasLayout>();
    } else if (type == "Grid") {
      grid = widget.setLayout<GridLayout>();
      grid->setSpacing(node.spacing.value_or(grid->spacing()));
      grid->setMargins(Margins::uniform(node.padding.value_or(grid->margins().left)));

      for (int column = 0; column < columns; ++column) {
        grid->setColumnStretch(column, 1);
      }
    } else {
      if (type == "HBox") {
        box = widget.setLayout<HBoxLayout>();
      } else {
        box = widget.setLayout<VBoxLayout>();
      }

      box->setSpacing(node.spacing.value_or(box->spacing()));
      box->setMargins(Margins::uniform(node.padding.value_or(box->margins().left)));
    }
  }

  void add(Widget* item, const LayoutNode& child, size_t index) const {
    if (auto* spring = dynamic_cast<Spring*>(item)) {
      spring->setWeight(child.stretch.value_or(1));
    }

    if (canvas != nullptr) {
      canvas->addWidget(item, {.x = child.x.value_or(0.F), .y = child.y.value_or(0.F)});
    } else if (grid != nullptr) {
      grid->addWidget(item, static_cast<int>(index) / columns, static_cast<int>(index) % columns);
    } else {
      box->addWidget(item, child.stretch.value_or(dynamic_cast<Spring*>(item) != nullptr ? 1 : 0));
    }
  }
};

// Keep the binding with its widget, including on a failed load. Signal::emit
// snapshots subscribers, so an earlier callback can replace the form before
// this callback runs.
void bindText(Widget& widget, String source, std::function<void(std::string)> apply, const WidgetFactory::Control* control = nullptr) {
  struct Binding {
    ScopedConnection changed;
    bool updating{};
  };

  auto binding = std::make_shared<Binding>();
  binding->changed = translations().changed.connectScoped([weak = std::weak_ptr(binding), source = std::move(source), apply = std::move(apply)] {
    if (auto current = weak.lock(); current && current->changed.connected()) {
      current->updating = true;
      apply(source.str());
      current->updating = false;
    }
  });

  widget.destroyed.connect([binding](Object*) {
    binding->changed.disconnect();
  });

  // A translated default becomes literal data as soon as the field is edited.
  if (control && control->signal == "textChanged" && control->subscribe) {
    control->subscribe([binding] {
      if (!binding->updating) {
        binding->changed.disconnect();
      }
    });
  }
}

struct Instance {
  std::string prefix;
  std::optional<std::string> text;
  bool translatable;
  std::optional<std::string> horizontal;
  std::optional<std::string> vertical;
  std::optional<float> value;
  std::optional<bool> checked;
  std::optional<bool> tristate;
  std::optional<std::string> checkState;
  std::string action;
  Widget* control{};

  std::string qualify(const std::string& name) const {
    return name.empty() ? name : prefix + name;
  }
};

class Builder {
public:
  Builder(DiagnosticBag& diagnostics, const WidgetFactory& factory, std::string_view name, std::string_view contents)
  : m_diagnostics(diagnostics)
  , m_factory(factory)
  , m_draftName(name)
  , m_draftText(contents) {}

  Widget* add(Widget& parent, const LayoutNode& node, std::string_view path, unsigned depth = 0, Instance* instance = nullptr) {
    if (depth > layout_detail::gkMaxDepth || ++m_count > layout_detail::gkMaxWidgets) {
      m_diagnostics.error("{}", trFormat("{} exceeds the layout depth or widget limit", path));
      return nullptr;
    }

    // Resolve locally so the declaration can be reused when a plugin becomes available.
    auto type = node.type;
    if (!node.baseClass.empty() && !type.empty() && !layout_detail::isContainerType(type) && !m_factory.find(type) && !m_factory.findLayout(type)) {
      type = node.baseClass;
    }

    if ((!node.properties.empty() && node.type != "TabWidget") || !layout_detail::validProperties(node) || (!node.baseClass.empty() && type.empty()) || (node.columns && type != "Grid") ||
        (node.dialStyle && type != "Dial" && (node.baseClass != "Dial" || !m_factory.find(type)))) {
      m_diagnostics.error("{}", trFormat("{} has invalid properties", path));
      return nullptr;
    }

    const auto id = instance ? instance->qualify(node.id) : node.id;
    const auto* proxy = instance && node.id == "control" ? instance : nullptr;
    if (!id.empty() && !m_ids.insert(id).second) {
      m_diagnostics.error("{}", trFormat("{} reuses widget id '{}'", path, id));
      return nullptr;
    }

    const auto& children = node.children;
    if (type.empty()) {
      if (node.text) {
        type = "Label";
      } else {
        type = std::ranges::any_of(children, positioned) ? "Canvas" : "VBox";
      }
    }

    // An instance passes its resolved caption to its control. In particular,
    // an explicitly empty caption overrides the control's file-backed default.
    const bool inherited = proxy != nullptr && proxy->text.has_value();
    std::optional<std::string> loaded;
    if (node.textFromFile && node.text.has_value() && !inherited) {
      if (*node.text == m_draftName) {
        if (m_draftText.size() <= layoutText::gkMaxTextSize && m_draftText.size() <= m_textBudget) {
          loaded.emplace(m_draftText);
        }
      } else {
        loaded = layoutText::readText(m_factory.textDirectory(), *node.text, m_textBudget);
      }

      if (!loaded) {
        m_diagnostics.error("{}", trFormat("{} cannot read text file '{}'. Check its location and the 1 MiB file limit.", path, *node.text));
        return nullptr;
      }

      m_textBudget -= loaded->size();
      textFiles.push_back(*node.text);
    }

    const auto& declared = loaded ? loaded : node.text;
    const auto& text = inherited ? proxy->text : declared;
    const bool translatable = inherited ? proxy->translatable : node.translatable;
    const auto& horizontal = proxy && proxy->horizontal ? proxy->horizontal : node.horizontalTextAlignment;
    const auto& vertical = proxy && proxy->vertical ? proxy->vertical : node.verticalTextAlignment;
    const auto caption = [&] {
      return translatable && text ? tr(*text) : text.value_or("");
    };

    const bool overrideState = proxy && (proxy->checked || proxy->checkState);
    const auto checked = overrideState ? proxy->checked : node.checked;
    const auto& checkState = overrideState ? proxy->checkState : node.checkState;
    const auto tristate = proxy && proxy->tristate ? proxy->tristate : node.tristate;
    const auto value = proxy && proxy->value ? proxy->value : node.value;
    const auto& action = proxy && !proxy->action.empty() ? proxy->action : node.action;
    Widget* widget = nullptr;
    if (layout_detail::isContainerType(type) && (type != "HeaderedGroupBox" || !children.empty())) {
      if (tristate || checkState) {
        m_diagnostics.error("{}", trFormat("{} requires a check box for tristate or checkState", path));
        return nullptr;
      }

      auto bindGroup = [&](auto* group) {
        controls.emplace(group, WidgetFactory::describe(*group));
        actions.emplace_back(group, action);
        if (translatable && text) {
          bindText(*group, String::tr(*text), [group](std::string title) {
            group->setTitle(std::move(title));
          });
        }

        widget = group;
      };

      if (type == "GroupBox") {
        bindGroup(parent.emplaceChild<GroupBox>(caption()));
      } else if (type == "HeaderedGroupBox") {
        auto* group = parent.emplaceChild<HeaderedGroupBox>(caption());
        if (checked) {
          group->setCheckable(true);
          group->setChecked(*checked);
        }

        bindGroup(group);
      } else {
        widget = parent.emplaceChild<Widget>();
      }

      const Placement placement(*widget, node, type);
      for (size_t i = 0; i < children.size(); ++i) {
        const auto& child = children.at(i);
        auto* item = add(*widget, child, std::format("{}.children[{}]", path, i), depth + 1, instance);
        if (item == nullptr) {
          return nullptr;
        }

        placement.add(item, child, i);
      }
    } else if (!children.empty()) {
      m_diagnostics.error("{}", trFormat("{} cannot contain children of type {}", path, type));
      return nullptr;
    } else if (const auto* definition = m_factory.findLayout(type)) {
      if (!m_active.insert(type).second) {
        m_diagnostics.error("{}", trFormat("{} recursively instantiates '{}'", path, type));
        return nullptr;
      }

      Instance nested{id.empty() ? std::format("@{}.", m_count) : id + ".", text, translatable, horizontal, vertical, value, checked, tristate, checkState, action};
      widget = parent.emplaceChild<Widget>();
      auto* layout = widget->setLayout<VBoxLayout>();
      layout->setMargins({});
      auto* body = add(*widget, definition->root, std::format("{}.{}", path, type), depth + 1, &nested);
      m_active.erase(type);
      if (!body) {
        return nullptr;
      }

      layout->addWidget(body);
      for (auto link : definition->connections) {
        link.sender = nested.qualify(link.sender);
        link.receiver = nested.qualify(link.receiver);
        connections.push_back(std::move(link));
      }

      if (!nested.control && (horizontal || vertical)) {
        m_diagnostics.error("{}", trFormat("{} has no control for text alignment", path));
        return nullptr;
      }

      if (nested.control) {
        const auto it = controls.find(nested.control);
        if (it == controls.end()) {
          m_diagnostics.error("{}", trFormat("{} must designate a control with widget properties", path));
          return nullptr;
        }

        auto forwarded = it->second;
        forwarded.widget = widget;
        controls.emplace(widget, std::move(forwarded));
        proxies.emplace(nested.control->objectName(), id);
      }
    } else if (const auto* create = m_factory.find(type)) {
      WidgetFactory::Properties args;
      args.text = caption();
      args.placeholder = node.translatable && !node.placeholder.empty() ? tr(node.placeholder) : node.placeholder;
      args.readOnly = node.readOnly;
      args.checked = checked;
      args.tristate = tristate;
      args.checkState = checkState;
      args.minimum = node.minimum;
      args.maximum = node.maximum;
      args.value = value.value_or(args.minimum);
      args.step = node.step;
      auto control = (*create)(parent, args);
      widget = control.widget;
      if (!widget || widget->parentWidget() != &parent) {
        m_diagnostics.error("{}", trFormat("{} has invalid properties for {}", path, type));
        return nullptr;
      }

      if (!node.properties.empty()) {
        const auto custom = Json::parse(node.properties, nullptr, false);
        auto* tabs = dynamic_cast<TabWidget*>(widget);
        if (tabs == nullptr || !layout_detail::validTabProperties(custom)) {
          m_diagnostics.error("{}", trFormat("{} has invalid tab properties", path));
          return nullptr;
        }

        if (custom.contains("mouseNavigation")) {
          tabs->setMouseNavigationEnabled(custom.at("mouseNavigation").get<bool>());
        }

        if (custom.contains("scrollButtons")) {
          tabs->setScrollButtonsVisible(custom.at("scrollButtons").get<bool>());
        }

        if (custom.contains("movable")) {
          tabs->setMovable(custom.at("movable").get<bool>());
        }

        if (custom.contains("closable")) {
          tabs->setTabsClosable(custom.at("closable").get<bool>());
        }

        if (custom.contains("addButton")) {
          tabs->setAddButtonVisible(custom.at("addButton").get<bool>());
        }

        // Named tabs may share a single view populated by the controller.
        const bool separatePages = custom.contains("pages");
        if (const auto pages = custom.find(separatePages ? "pages" : "tabs"); pages != custom.end()) {
          for (const auto& [page, label] : pages->items()) {
            const auto& title = label.get_ref<const std::string&>();
            if (tabs->addNamedTab(page, translatable ? tr(title) : title) < 0) {
              m_diagnostics.error("{}", trFormat("Invalid tab key {}", page));
              return nullptr;
            }

            if (separatePages) {
              tabTargets.push_back({.tabs = tabs, .id = instance != nullptr ? instance->qualify(page) : page, .keys = {page}, .isPage = true});
            }

            if (translatable) {
              bindText(*tabs, String::tr(title), [tabs, key = page](std::string value) {
                tabs->setTabText(tabs->indexOfKey(key), std::move(value));
              });
            }
          }
        }

        const auto addButtons = [&](const Json& buttons, const std::string& key) {
          for (const auto& [position, label] : buttons.items()) {
            const auto side = position == "leading" ? TabWidget::Side::Leading : TabWidget::Side::Trailing;
            const auto apply = [tabs, side, key](const std::string& text) {
              if (key.empty()) {
                tabs->setBarButton(side, text);
              } else {
                tabs->setTabButton(tabs->indexOfKey(key), side, text);
              }
            };
            const auto& title = label.get_ref<const std::string&>();
            apply(translatable ? tr(title) : title);
            if (translatable) {
              bindText(*tabs, String::tr(title), apply);
            }
          }
        };

        if (custom.contains("barButtons")) {
          addButtons(custom.at("barButtons"), {});
        }

        if (custom.contains("tabButtons")) {
          for (const auto& [key, buttons] : custom.at("tabButtons").items()) {
            addButtons(buttons, key);
          }
        }

        if (const auto targets = custom.find("visibleOn"); targets != custom.end()) {
          for (const auto& [name, pages] : targets->items()) {
            TabTarget target{.tabs = tabs, .id = instance != nullptr ? instance->qualify(name) : name, .keys = {}};
            for (const auto& page : pages) {
              const auto& key = page.get_ref<const std::string&>();
              target.keys.push_back(key);
            }

            tabTargets.push_back(std::move(target));
          }
        }
      }

      if (auto* paragraph = dynamic_cast<MultiLineLabel*>(widget)) {
        paragraph->setWordWrap(node.wordWrap);
        paragraph->setScrollable(node.scrollable);
      } else if (auto* editor = dynamic_cast<TextEdit*>(widget)) {
        editor->setWordWrap(node.wordWrap);
      }

      if (node.dialStyle) {
        auto* dial = dynamic_cast<Dial*>(widget);
        const auto style = dialStyleFromName(*node.dialStyle);
        if (!dial || !style) {
          m_diagnostics.error("{}", trFormat("{} has invalid properties for {}", path, type));
          return nullptr;
        }

        dial->setDialStyle(*style);
      }

      if (translatable && text && control.setText) {
        bindText(*widget, String::tr(*text), control.setText, &control);
      }

      if (node.translatable && !node.placeholder.empty() && control.setPlaceholder) {
        bindText(*widget, String::tr(node.placeholder), control.setPlaceholder);
      }

      controls.emplace(widget, std::move(control));
      actions.emplace_back(widget, action);
    } else {
      m_diagnostics.error("{}", trFormat("{} has unknown widget type '{}'", path, type));
      return nullptr;
    }

    if ((horizontal || vertical) && !m_factory.findLayout(type)) {
      auto* button = dynamic_cast<AbstractButton*>(widget);
      if (!button) {
        m_diagnostics.error("{}", trFormat("{} requires a button for text alignment", path));
        return nullptr;
      }

      if (horizontal) {
        button->setHorizontalTextAlignment(*horizontal == "left" ? Alignment::Leading : *horizontal == "right" ? Alignment::Trailing : Alignment::Center);
      }

      if (vertical) {
        button->setVerticalTextAlignment(*vertical == "top" ? Alignment::Leading : *vertical == "bottom" ? Alignment::Trailing : Alignment::Center);
      }
    }

    if (proxy) {
      instance->control = widget;
    }

    widget->setObjectName(id);
    if (!node.toolTip.empty()) {
      widget->setToolTip(node.translatable ? tr(node.toolTip) : node.toolTip);
      if (node.translatable) {
        bindText(*widget, String::tr(node.toolTip), [widget](std::string value) {
          widget->setToolTip(std::move(value));
        });
      }
    }

    if (node.buddy) {
      buddies.emplace_back(dynamic_cast<Label*>(widget), instance ? instance->qualify(*node.buddy) : *node.buddy);
    }

    if (node.tabIndex) {
      widget->setTabIndex(*node.tabIndex);
    }

    if (node.tabStop) {
      widget->setTabStop(*node.tabStop);
    }

    widget->setEnabled(node.enabled);
    if (node.developerOnly) {
      developerWidgets.push_back(widget);
    }

    widget->setVisible(node.visible);
    if (node.width) {
      widget->setFixedWidth(*node.width);
    }

    if (node.height) {
      widget->setFixedHeight(*node.height);
    }

    if (node.styleSheet && !widget->setStyleSheet(*node.styleSheet)) {
      m_diagnostics.error("{}", trFormat("{} has an invalid style sheet", path));
      return nullptr;
    }

    return widget;
  }

  struct TabTarget {
    TabWidget* tabs;
    std::string id;
    std::vector<std::string> keys;
    bool isPage{};
  };

  std::vector<TabTarget> tabTargets;
  std::unordered_map<const Widget*, WidgetFactory::Control> controls;
  std::vector<LayoutConnection> connections;
  std::unordered_map<std::string, std::string> proxies;
  std::vector<std::string> textFiles;
  std::vector<Widget*> developerWidgets;
  std::vector<std::pair<Label*, std::string>> buddies;
  std::vector<std::pair<Widget*, std::string>> actions;

private:
  DiagnosticBag& m_diagnostics;
  const WidgetFactory& m_factory;
  std::string_view m_draftName;
  std::string_view m_draftText;
  std::unordered_set<std::string> m_ids;
  std::unordered_set<std::string> m_active;
  size_t m_count = 0;
  // Bound repeated references to the same file as well as independent files.
  size_t m_textBudget = 16 * layoutText::gkMaxTextSize;
};

auto signalsForControl(const auto& controls, const Widget& widget) {
  std::vector<std::string_view> signals;
  if (const auto it = controls.find(&widget); it != controls.end()) {
    const auto& control = it->second;
    if (!control.signal.empty()) {
      signals.push_back(control.signal);
    }

    if (control.subscribeText && control.signal != "textChanged") {
      signals.push_back("textChanged");
    }
  }

  signals.insert(signals.end(), {"visibilityChanged", "enabledChanged"});
  return signals;
}

std::string_view propertySignal(std::string_view slot) {
  if (slot == "setText") {
    return "textChanged";
  }

  if (slot == "setValue") {
    return "valueChanged";
  }

  if (slot == "setChecked" || slot == "setCheckState") {
    return "toggled";
  }

  if (slot == "setEnabled") {
    return "enabledChanged";
  }

  if (slot == "setVisible") {
    return "visibilityChanged";
  }

  return {};
}

bool binding(const LayoutConnection& link) {
  return !link.value && !link.receiver.empty() && link.signal != "clicked" && !propertySignal(link.slot).empty();
}

auto slotsForControl(const auto& controls, const Widget& widget) {
  std::vector<std::string_view> slots{"show", "hide", "enable", "disable", "toggleVisible", "setVisible", "setEnabled"};
  if (const auto it = controls.find(&widget); it != controls.end()) {
    const auto& control = it->second;
    if (control.setText) {
      slots.insert(slots.end(), {"setText", "clear"});
    }

    if (control.checkable) {
      slots.insert(slots.end(), {"toggle", "setChecked"});
    }

    if (control.tristate) {
      slots.push_back("setCheckState");
    }

    if (control.numeric) {
      slots.push_back("setValue");
    }
  }

  return slots;
}
} // namespace

std::vector<std::string_view> JsonLayout::signalsFor(const Widget& widget) const {
  return signalsForControl(m_controls, widget);
}

std::vector<std::string_view> JsonLayout::slotsFor(const Widget& widget) const {
  return slotsForControl(m_controls, widget);
}

namespace {
bool parseLayout(std::string_view json, LayoutDefinition& definition, DiagnosticBag& diagnostics, std::string* sourceHeader = nullptr) {
  const auto document = Json::parse(json, nullptr, false);
  if (document.is_discarded()) {
    diagnostics.error("{}", tr("Invalid layout JSON"));
    return false;
  }

  std::string error;
  if (!decodeLayout(document, definition, error, tr)) {
    diagnostics.error("{}", error);
    return false;
  }

  if (sourceHeader) {
    *sourceHeader = document.contains("sourceHeader") ? document["sourceHeader"].get<std::string>() : std::string{};
  }

  return true;
}
} // namespace

bool JsonLayout::registerLayout(std::string name, std::string_view json, DiagnosticBag& diagnostics, std::string category) {
  LayoutDefinition definition;
  return parseLayout(json, definition, diagnostics) && registerLayout(std::move(name), definition, diagnostics, std::move(category));
}

bool JsonLayout::registerLayout(std::string name, const LayoutDefinition& definition, DiagnosticBag& diagnostics, std::string category) {
  if (name.empty() || layout_detail::isContainerType(name) || !m_factory.registerLayout(name, definition, std::move(category))) {
    diagnostics.error("{}", trFormat("Invalid or duplicate widget type '{}'", name));
    return false;
  }

  return true;
}

struct JsonLayout::DeveloperWidgets {
  std::vector<Widget*> widgets;
  ScopedConnection changed;
};

void JsonLayout::setDesignView(bool enabled) {
  if (m_designView != enabled) {
    m_designView = enabled;
    refreshDeveloperWidgets();
  }
}

void JsonLayout::refreshDeveloperWidgets() {
  if (!m_developerWidgets) {
    return;
  }

  std::vector<Widget*> pending;
  const auto clearInput = [this, &pending](Widget* root) {
    pending.push_back(root);
    while (!pending.empty()) {
      auto* item = pending.back();
      pending.pop_back();
      if (m_pressed == item) {
        m_pressed = nullptr;
      }

      item->setPressed(false);
      item->setHovered(false);
      item->setFocused(false);
      for (const auto& child : item->children()) {
        if (auto* control = dynamic_cast<Widget*>(child.get())) {
          pending.push_back(control);
        }
      }
    }
  };

  const bool hidden = !m_designView && !Application::developerMode();
  const std::weak_ptr<DeveloperWidgets> active = m_developerWidgets;
  for (auto* widget : m_developerWidgets->widgets) {
    if (widget == nullptr) {
      continue;
    }

    const auto* owner = widget->parentWidget();
    while (owner != nullptr && owner != this) {
      owner = owner->parentWidget();
    }

    if (owner == nullptr) {
      continue;
    }

    if (hidden) {
      clearInput(widget);
    }

    widget->setDeveloperHidden(hidden);
    // Visibility handlers may replace this form or change modes again.
    if (active.expired() || hidden != (!m_designView && !Application::developerMode())) {
      return;
    }
  }

  if (std::ranges::find(m_developerWidgets->widgets, nullptr) == m_developerWidgets->widgets.end()) {
    updateGeometry();
    setGeometry(geometry());
  }
}

namespace {
// HeaderedGroupBox creates its toggle before the declared layout children.

// Resolve every id before touching the live tree. Reordering ownership also
// keeps hit testing and focus traversal in visual order.
struct Reflow {
  Widget* parent;
  const LayoutNode* node;
  std::vector<Widget*> items;
};

bool planReflow(Widget& root, const LayoutNode& definition, std::deque<Reflow>& plan) {
  plan.push_back({.parent = &root, .node = &definition, .items = {}});
  for (size_t index = 0; index < plan.size(); ++index) {
    auto& group = plan.at(index);
    const auto& parent = *group.parent;
    const auto& node = *group.node;
    const auto children = layoutSelection::layoutChildren(parent);
    if (parent.layout() == nullptr || children.size() != node.children.size() || (!node.id.empty() && parent.objectName() != node.id) || !layout_detail::validProperties(node) ||
        (node.columns && node.type != "Grid") || (!node.type.empty() && !layout_detail::isContainerType(node.type))) {
      return false;
    }

    std::unordered_map<std::string_view, Widget*> available;
    for (const auto& child : children) {
      auto* item = dynamic_cast<Widget*>(child.get());
      if (item == nullptr || item->objectName().empty() || !available.emplace(item->objectName(), item).second) {
        return false;
      }
    }

    for (const auto& child : node.children) {
      const auto entry = available.extract(child.id);
      if (entry.empty() || !layout_detail::validProperties(child)) {
        return false;
      }

      auto* item = entry.mapped();
      if (!child.children.empty()) {
        plan.push_back({.parent = item, .node = &child, .items = {}});
      }

      group.items.push_back(item);
    }
  }

  return true;
}

void applyMetrics(LayoutDefinition& form, const LayoutMetrics& metrics) {
  std::deque<LayoutNode*> nodes{&form.root};
  while (!nodes.empty()) {
    auto& node = *nodes.front();
    nodes.pop_front();
    if (!node.height && (node.type == "PushButton" || node.baseClass == "PushButton")) {
      node.height = metrics.buttonHeight;
    }

    if (!node.children.empty()) {
      if (!node.spacing) {
        node.spacing = metrics.spacing;
      }

      if (!node.padding) {
        node.padding = metrics.padding;
      }
    }

    for (auto& child : node.children) {
      nodes.push_back(&child);
    }
  }
}
} // namespace

bool JsonLayout::loadFile(std::string_view name, std::string_view platform, DiagnosticBag& diagnostics, const LayoutMetrics& metrics) {
  namespace fs = std::filesystem;
  constexpr std::string_view suffix = ".ui.json";
  constexpr std::string_view tokens = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-";
  if (!name.ends_with(suffix) || name.size() <= suffix.size() || !layoutText::validTextPath(name) || platform.find_first_not_of(tokens) != std::string_view::npos) {
    diagnostics.error("{}", tr("Invalid layout name or platform"));
    return false;
  }

  const auto stem = name.substr(0, name.size() - suffix.size());
  const auto& directory = m_factory.textDirectory();
  const auto read = [&](std::string_view direction, std::optional<LayoutDefinition>& result) {
    for (const auto profile : {platform, std::string_view{}}) {
      const auto file = std::format("{}{}{}{}{}", stem, profile.empty() ? "" : ".", profile, direction, suffix);
      if (file.starts_with(":/")) {
        if (!Resource::exists(file)) {
          continue;
        }
      } else {
        std::error_code error;
        const auto path = directory / fs::path(std::u8string(file.begin(), file.end()));
        if (!directory.empty() && fs::symlink_status(path, error).type() == fs::file_type::not_found) {
          continue;
        }
      }

      const auto text = layoutText::readText(directory, file);
      if (!text) {
        diagnostics.error("{}", trFormat("Cannot read layout '{}'", file));
        return false;
      }

      return parseLayout(*text, result.emplace(), diagnostics);
    }

    return true;
  };

  std::optional<LayoutDefinition> form;
  if (!read("", form)) {
    return false;
  }

  if (!form) {
    diagnostics.error("{}", trFormat("Cannot find layout '{}'", name));
    return false;
  }

  OrientationLayouts variants;
  return read(".horizontal", variants.horizontal) && read(".vertical", variants.vertical) && loadAdaptive(std::move(*form), std::move(variants), diagnostics, metrics);
}

bool JsonLayout::loadAdaptive(LayoutDefinition form, OrientationLayouts variants, DiagnosticBag& diagnostics, const LayoutMetrics& metrics) {
  applyMetrics(form, metrics);
  if (!variants.horizontal && !variants.vertical) {
    return load(form, diagnostics);
  }

  for (auto* variant : {&variants.horizontal, &variants.vertical}) {
    if (!*variant) {
      variant->emplace(form);
    } else {
      applyMetrics(**variant, metrics);
    }
  }

  return build(form, diagnostics, {}, {}, std::make_shared<OrientationLayouts>(std::move(variants)));
}

bool JsonLayout::load(std::string_view json, DiagnosticBag& diagnostics, std::string* sourceHeader) {
  LayoutDefinition definition;
  return parseLayout(json, definition, diagnostics, sourceHeader) && load(definition, diagnostics);
}

bool JsonLayout::load(const LayoutDefinition& definition, DiagnosticBag& diagnostics) {
  return build(definition, diagnostics, {}, {});
}

bool JsonLayout::loadDraft(std::string_view json, DiagnosticBag& diagnostics, std::string_view name, std::string_view contents) {
  LayoutDefinition definition;
  return parseLayout(json, definition, diagnostics) && build(definition, diagnostics, name, contents);
}

bool JsonLayout::build(const LayoutDefinition& definition, DiagnosticBag& diagnostics, std::string_view draftName, std::string_view draftText, std::shared_ptr<OrientationLayouts> variants) {
  Widget staging;
  Builder builder(diagnostics, m_factory, draftName, draftText);
  builder.connections = definition.connections;
  auto* root = builder.add(staging, definition.root, "$");
  if (!root) {
    return false;
  }

  if (variants) {
    for (const auto* variant : {&variants->horizontal, &variants->vertical}) {
      std::deque<Reflow> plan;
      if (!variant->has_value() || !planReflow(*root, (*variant)->root, plan)) {
        diagnostics.error("{}", tr("Orientation layout does not match the named controls in this form"));
        return false;
      }
    }
  }

  // Tab pages remain siblings so the parent layout owns their geometry.
  std::unordered_set<Widget*> pages;
  for (auto& page : builder.tabTargets) {
    auto* target = dynamic_cast<Widget*>(staging.findChild(page.id));
    if (target == nullptr || (page.isPage && target->parentWidget() != page.tabs->parentWidget()) || dynamic_cast<TabWidget*>(target) != nullptr || !pages.insert(target).second) {
      diagnostics.error("{}", trFormat("Invalid or duplicate tab page '{}'", page.id));
      return false;
    }

    for (const auto* parent = page.tabs->parentWidget(); parent != nullptr; parent = parent->parentWidget()) {
      if (target == parent) {
        diagnostics.error("{}", trFormat("Tab visibility cannot control its parent '{}'", page.id));
        return false;
      }
    }

    // A visibility callback can replace the form while the tab signal is dispatching.
    const auto lifetime = std::make_shared<bool>(true);
    const auto expire = [lifetime](Object*) {
      *lifetime = false;
    };
    target->destroyed.connect(expire);
    page.tabs->destroyed.connect(expire);
    const auto show = [lifetime, tabs = page.tabs, target, keys = std::move(page.keys)](int) {
      if (*lifetime) {
        target->setVisible(std::ranges::contains(keys, tabs->tabKey(tabs->currentIndex())));
      }
    };
    show(page.tabs->currentIndex());
    page.tabs->currentChanged.connect(show);
  }

  for (auto& [label, name] : builder.buddies) {
    auto* target = dynamic_cast<Widget*>(staging.findChild(name));
    if (!label || name.empty() || !target || target == label) {
      diagnostics.error("{}", trFormat("Invalid label buddy '{}'", name));
      return false;
    }

    label->setBuddy(target);
  }

  const auto contains = [](const auto& names, std::string_view key) {
    return std::ranges::find(names, key) != names.end();
  };

  for (std::size_t index = 0; index < builder.connections.size(); ++index) {
    const auto& connection = builder.connections[index];
    const auto* sender = dynamic_cast<Widget*>(staging.findChild(connection.sender));
    if (connection.sender.empty() || !sender || connection.signal.empty() || !contains(signalsForControl(builder.controls, *sender), connection.signal)) {
      diagnostics.error("{}", trFormat("Invalid sender or signal '{}.{}' at connections[{}]", connection.sender, connection.signal, index));
      return false;
    }

    const auto* receiver = dynamic_cast<Widget*>(staging.findChild(connection.receiver));
    if (connection.slot.empty() || (!connection.receiver.empty() && (!receiver || !contains(slotsForControl(builder.controls, *receiver), connection.slot)))) {
      diagnostics.error("{}", trFormat("Invalid receiver or slot '{}.{}' at connections[{}]", connection.receiver, connection.slot, index));
      return false;
    }
  }

  m_textFiles = std::move(builder.textFiles);
  m_connections = std::move(builder.connections);
  // Match each property separately. A checkable button can share both its
  // caption and its checked state with different controls.
  const auto matches = [](std::string_view signal, std::string_view slot) {
    return propertySignal(slot) == (signal == "checkStateChanged" ? "toggled" : signal);
  };

  std::vector<const Connection*> initial;
  for (auto it = m_connections.begin(); it != m_connections.end(); ++it) {
    const auto& link = *it;
    if (!binding(link)) {
      continue;
    }

    const auto reverse = std::find_if(std::next(it), m_connections.end(), [&](const Connection& other) {
      return other.sender == link.receiver && other.receiver == link.sender && binding(other) && matches(link.signal, other.slot) && matches(other.signal, link.slot);
    });

    if (reverse == m_connections.end()) {
      continue;
    }

    initial.push_back(&link);
    // Snap before emitting because a repeated integer produces no reverse signal.
    if (link.signal == "valueChanged" && reverse->signal == "valueChanged") {
      auto* from = staging.findChild(link.sender);
      auto* to = staging.findChild(link.receiver);
      if (dynamic_cast<SpinBox*>(from)) {
        std::swap(from, to);
      }

      if (auto* slider = dynamic_cast<AbstractSlider*>(from); slider && dynamic_cast<SpinBox*>(to)) {
        slider->setIntegralValues(true);
      }
    }
  }

  m_variants = std::move(variants);
  m_proxies = std::move(builder.proxies);
  m_pressed = nullptr;
  auto previous = takeChild(m_root);
  m_root = root;
  adoptChild(staging.takeChild(root));
  m_controls = std::move(builder.controls);
  m_developerWidgets.reset();
  if (!builder.developerWidgets.empty()) {
    m_developerWidgets = std::make_shared<DeveloperWidgets>();
    auto& widgets = m_developerWidgets->widgets;
    widgets = std::move(builder.developerWidgets);
    const std::weak_ptr<DeveloperWidgets> active = m_developerWidgets;
    root->destroyed.connect([active, this](Object*) {
      if (!active.expired()) {
        m_root = nullptr;
        m_pressed = nullptr;
        m_developerWidgets.reset();
      }
    });

    for (size_t index = 0; index < widgets.size(); ++index) {
      auto* item = widgets.at(index);
      item->m_developerHidden = !m_designView && !Application::developerMode();
      item->destroyed.connect([active, index](Object*) {
        if (const auto group = active.lock()) {
          group->widgets.at(index) = nullptr;
        }
      });
    }

    m_developerWidgets->changed = Application::developerModeChanged().connectScoped([active, this](bool) {
      if (!active.expired()) {
        refreshDeveloperWidgets();
      }
    });
  }

  for (auto& [widget, name] : builder.actions) {
    auto& control = m_controls.at(widget);
    if (name.empty()) {
      name = control.signal;
    }

    if (control.subscribe) {
      control.subscribe([this, &control, name = std::move(name)] {
        if (m_pending || !m_connections.empty()) {
          changed(*control.widget, control.signal, name, control.read ? control.read() : std::string{});
        }
      });
    }

    if (control.subscribeText && control.signal != "textChanged") {
      control.subscribeText([this, &control] {
        if (!m_connections.empty()) {
          changed(*control.widget, "textChanged", "textChanged", control.readText());
        }
      });
    }
  }

  // Containers and spacers have these properties too. Subscribe once per
  // source, even when several receivers listen to the same change.
  std::unordered_set<Widget*> observed;
  for (const auto& link : m_connections) {
    if (link.signal != "visibilityChanged" && link.signal != "enabledChanged") {
      continue;
    }

    auto* item = widget(link.sender);
    if (!observed.insert(item).second) {
      continue;
    }

    item->visibilityChanged.connect([this, item](bool visible) {
      changed(*item, "visibilityChanged", "visibilityChanged", visible ? "true" : "false");
    });

    item->enabledChanged.connect([this, item](bool enabled) {
      changed(*item, "enabledChanged", "enabledChanged", enabled ? "true" : "false");
    });
  }

  if (m_variants) {
    const auto& active = m_orientation == ViewportOrientation::Landscape ? m_variants->horizontal : m_variants->vertical;
    if (!active || !reflow(*active, diagnostics)) {
      return false;
    }
  } else {
    root->setGeometry(contentsRect());
  }

  for (const auto* link : initial) {
    auto* sender = widget(link->sender);
    if (link->signal == "visibilityChanged") {
      invoke(*link, sender->isVisible() ? "true" : "false");
    } else if (link->signal == "enabledChanged") {
      invoke(*link, sender->isLocallyEnabled() ? "true" : "false");
    } else if (link->signal == "textChanged" && m_controls.at(sender).readText) {
      invoke(*link, m_controls.at(sender).readText());
    } else {
      invoke(*link, value(link->sender));
    }
  }

  updateGeometry();
  return true;
}

Widget* JsonLayout::widget(std::string_view id) const {
  return id.empty() ? nullptr : dynamic_cast<Widget*>(findChild(id));
}

bool JsonLayout::setCanvasPosition(Widget& item, Vec2 offset) {
  auto* parent = item.parentWidget();
  auto* ancestor = parent;
  while (ancestor && ancestor != this) {
    ancestor = ancestor->parentWidget();
  }

  if (!ancestor || !std::isfinite(offset.x) || !std::isfinite(offset.y)) {
    return false;
  }

  auto* canvas = dynamic_cast<CanvasLayout*>(parent->layout());
  if (!canvas || !canvas->moveWidget(item, offset)) {
    return false;
  }

  parent->updateGeometry();
  canvas->setGeometry(parent->contentsRect());
  return true;
}

bool JsonLayout::isCanvas() const noexcept {
  return m_root && dynamic_cast<CanvasLayout*>(m_root->layout());
}

bool JsonLayout::reflow(std::string_view json, DiagnosticBag& diagnostics) {
  LayoutDefinition definition;
  return parseLayout(json, definition, diagnostics) && reflow(definition, diagnostics);
}

bool JsonLayout::reflow(const LayoutDefinition& definition, DiagnosticBag& diagnostics) {
  std::deque<Reflow> plan;
  if (m_root == nullptr || !planReflow(*m_root, definition.root, plan)) {
    diagnostics.error("{}", tr("Each device layout must reference every child of its container exactly once by name"));
    return false;
  }

  for (const auto& [parent, node, items] : plan) {
    const auto type = node->type.empty() && std::ranges::any_of(node->children, positioned) ? "Canvas" : std::string_view(node->type);
    const Placement placement(*parent, *node, type);
    size_t index = 0;
    for (auto* item : items) {
      parent->adoptChild(parent->takeChild(item));
      placement.add(item, node->children.at(index), index);
      ++index;
    }
  }

  m_root->setGeometry(contentsRect());
  return true;
}

int JsonLayout::childCount() const noexcept {
  if (!m_root) {
    return 0;
  }

  return m_root->layout() != nullptr ? static_cast<int>(layoutSelection::layoutChildren(*m_root).size()) : 1;
}

Widget* JsonLayout::childAt(int index) const noexcept {
  if (index < 0 || index >= childCount()) {
    return nullptr;
  }

  return m_root->layout() != nullptr ? layoutSelection::layoutChild(*m_root, static_cast<size_t>(index)) : m_root;
}

int JsonLayout::indexAt(Vec2 point) const noexcept {
  if (!m_root || !isVisible() || !m_root->isVisible() || !contentsRect().contains(point)) {
    return -1;
  }

  for (int i = childCount() - 1; i >= 0; --i) {
    auto* item = childAt(i);
    if (item && item->isVisible() && item->geometry().contains(point)) {
      return i;
    }
  }

  return -1;
}

Widget* JsonLayout::widgetAt(Vec2 point) const noexcept {
  auto* hit = childAt(indexAt(point));
  if (!hit && isVisible() && dynamic_cast<HeaderedGroupBox*>(m_root) && m_root->isVisible() && contentsRect().contains(point)) {
    hit = m_root;
  }

  while (hit) {
    const auto& nodes = hit->children();
    auto child = std::find_if(nodes.rbegin(), nodes.rend(), [&](const auto& node) {
      const auto* widget = dynamic_cast<const Widget*>(node.get());
      return widget && widget->isVisible() && widget->geometry().contains(point);
    });

    if (child == nodes.rend()) {
      break;
    }

    hit = static_cast<Widget*>(child->get());
  }

  return hit;
}

std::string JsonLayout::value(std::string_view id) const {
  const auto it = m_controls.find(widget(id));
  return it != m_controls.end() && it->second.read ? it->second.read() : std::string{};
}

bool JsonLayout::setValue(std::string_view id, std::string_view value) {
  const auto it = m_controls.find(widget(id));
  return it != m_controls.end() && it->second.write && it->second.write(value);
}

void JsonLayout::setGeometry(const Rect& rect) {
  Widget::setGeometry(rect);
  if (rect.width != rect.height && rect.width > 0 && rect.height > 0) {
    const auto direction = rect.width > rect.height ? ViewportOrientation::Landscape : ViewportOrientation::Portrait;
    if (direction != m_orientation) {
      m_orientation = direction;
      if (m_root != nullptr && m_variants) {
        DiagnosticBag diagnostics;
        const auto& active = direction == ViewportOrientation::Landscape ? m_variants->horizontal : m_variants->vertical;
        if (active && reflow(*active, diagnostics)) {
          return;
        }
      }
    }
  }

  if (m_root) {
    m_root->setGeometry(contentsRect());
  }
}

Size JsonLayout::sizeHint() const {
  return m_root != nullptr && m_root->isVisible() ? m_root->sizeHint() : Widget::sizeHint();
}

Size JsonLayout::minimumSizeHint() const {
  return m_root != nullptr && m_root->isVisible() ? m_root->minimumSizeHint() : Widget::minimumSizeHint();
}

void JsonLayout::render(render::Renderer& renderer, const Theme& theme) {
  if (!m_root || !isVisible()) {
    return;
  }

  updateLayout();
  renderer.pushClipRect(contentsRect());
  Widget::render(renderer, theme);
  renderer.popClipRect();
}

void JsonLayout::invoke(const Connection& connection, std::string_view value) {
  auto* target = widget(connection.receiver);
  if (!target) {
    return;
  }

  const auto& slot = connection.slot;
  if (slot == "show" || slot == "hide") {
    target->setVisible(slot == "show");
  } else if (slot == "enable" || slot == "disable") {
    target->setEnabled(slot == "enable");
  } else if (slot == "toggleVisible") {
    target->setVisible(!target->isVisible());
  } else if (slot == "toggle") {
    const auto state = this->value(connection.receiver);
    const bool tristate = m_controls.at(target).tristate;
    setValue(connection.receiver, state == "true" ? "false" : (tristate && state == "false") ? "partial" : "true");
  } else if (slot == "setVisible" || slot == "setEnabled" || slot == "setChecked") {
    if (value != "true" && value != "partial" && value != "false" && value != "1" && value != "0") {
      return;
    }

    const bool flag = value == "true" || value == "1" || value == "partial";
    if (slot == "setVisible") {
      target->setVisible(flag);
    } else if (slot == "setEnabled") {
      target->setEnabled(flag);
    } else {
      setValue(connection.receiver, flag ? "true" : "false");
    }
  } else if (slot == "setText" || slot == "clear") {
    if (slot == "clear") {
      value = {};
    }

    if (auto it = m_controls.find(target); it != m_controls.end() && it->second.setText) {
      it->second.setText(std::string(value));
    }
  } else if (slot == "setValue" || slot == "setCheckState") {
    setValue(connection.receiver, value);
  }
}

bool JsonLayout::handleEvent(const render::InputEvent& event) {
  if (!m_root || m_pending) {
    return false;
  }

  // Dispatch actions once the native controls have finished updating. Plugins
  // can rebuild the form from an action without destroying the sender mid-click.
  std::vector<PendingAction> pending;
  m_pending = &pending;
  const bool handled = dispatch(event);
  propagate(pending, true);
  return handled;
}

void JsonLayout::changed(const Widget& widget, std::string_view signal, std::string_view action, std::string value) {
  PendingAction change{{std::string(widget.objectName()), std::string(action), std::move(value)}, signal};
  if (m_pending) {
    m_pending->push_back(std::move(change));
    return;
  }

  std::vector<PendingAction> pending;
  pending.push_back(std::move(change));
  propagate(pending, false);
}

void JsonLayout::propagate(std::vector<PendingAction>& pending, bool notifyHost) {
  const auto tree = m_root->objectId();
  m_pending = &pending;
  // A slot may change another control. Queue those signals, allowing each
  // wire to fire once per input so cycles cannot recurse into the form.
  const auto direct = pending.size();
  std::vector<bool> fired(m_connections.size());
  std::vector<JsonLayoutEvent> outgoing;
  for (size_t i = 0; i < pending.size(); ++i) {
    auto [message, signal] = std::move(pending[i]);
    const auto count = outgoing.size();
    // Run internal connections before forwarding through each enclosing
    // instance. Only the outermost id emits the default action.
    for (;;) {
      for (size_t index = 0; index < m_connections.size(); ++index) {
        const auto& link = m_connections[index];
        if (!notifyHost && !binding(link)) {
          continue;
        }

        if (fired[index] || link.sender != message.id || link.signal != signal) {
          continue;
        }

        fired[index] = true;
        const auto& value = link.value ? *link.value : message.value;
        if (link.receiver.empty()) {
          outgoing.push_back({message.id, link.slot, value});
        } else {
          invoke(link, value);
        }
      }

      const auto proxy = m_proxies.find(message.id);
      if (proxy == m_proxies.end() || signal == "visibilityChanged" || signal == "enabledChanged") {
        break;
      }

      message.id = proxy->second;
    }

    if (notifyHost && i < direct && outgoing.size() == count) {
      outgoing.push_back(std::move(message));
    }
  }

  m_pending = nullptr;
  for (const auto& message : outgoing) {
    action.emit(message);
    if (m_root->objectId() != tree) {
      break;
    }
  }
}

bool JsonLayout::dispatch(const render::InputEvent& event) {
  using enum render::InputEventType;
  const auto key = event.type;
  FocusChain focus(*this);
  if (m_pressed && (!m_pressed->isEnabled() || !m_pressed->isVisible())) {
    m_pressed->setPressed(false);
    m_pressed->setFocused(false);
    m_pressed = nullptr;
  }

  const auto clearHover = [&](auto&& visit, Widget& item) -> void {
    item.setHovered(false);
    for (const auto& child : item.children()) {
      if (auto* widget = dynamic_cast<Widget*>(child.get())) {
        visit(visit, *widget);
      }
    }
  };

  if (key == KeyEscape && focus.handleEvent(event)) {
    return true;
  }

  if (key == FocusLost || key == KeyEscape || !isVisible() || !isEnabled()) {
    focus.handleEvent({.type = FocusLost});
    if (auto* tabs = dynamic_cast<TabWidget*>(focus.current())) {
      tabs->handleEvent(event);
    }

    if (auto* tree = dynamic_cast<TreeView*>(focus.current())) {
      const bool cancel = key == KeyEscape && tree->isDragging();
      tree->cancelDrag();
      if (cancel) {
        return true;
      }
    }

    if (key != KeyEscape) {
      clearHover(clearHover, *this);
    }

    if (m_pressed) {
      m_pressed->setPressed(false);
    }

    m_pressed = nullptr;
    if (auto* active = focus.current()) {
      active->setFocused(false);
    }

    return false;
  }

  const Vec2 point{event.x, event.y};
  if (key == MouseMove || key == MouseLeave || key == MouseWheel || key == MouseUp) {
    // The focused tree owns its pointer sequence, including a release
    // outside the row. Other trees still need motion to clear hover.
    for (auto* control : focus.controls()) {
      if (auto* tabs = dynamic_cast<TabWidget*>(control)) {
        if (tabs->handleEvent(event) && (key == MouseUp || key == MouseWheel)) {
          return true;
        }

        continue;
      }

      auto* tree = dynamic_cast<TreeView*>(control);
      if (!tree) {
        continue;
      }

      const bool captured = tree->isDragging();
      if (key == MouseLeave) {
        tree->clearHover();
      }

      const bool handled = tree->handleEvent(event);
      if (handled && (captured || key == MouseUp || key == MouseWheel)) {
        return true;
      }
    }
  }

  if (key == MouseMove || key == MouseLeave) {
    const bool handled = focus.handleEvent(event);
    clearHover(clearHover, *this);
    if (key == MouseMove) {
      for (auto* hit = widgetAt(point); hit && hit != this; hit = hit->parentWidget()) {
        hit->setHovered(hit->isEnabled());
      }

      setHovered(contentsRect().contains(point));
    }

    if (m_pressed != nullptr && event.leftButtonHeld == false) {
      m_pressed->setPressed(false);
      m_pressed = nullptr;
      return true;
    }

    if (key == MouseMove && m_pressed != nullptr) {
      if (auto* slider = dynamic_cast<AbstractSlider*>(m_pressed)) {
        slider->setValueFromPoint(point);
      }

      return true;
    }

    return handled;
  }

  if (key == MouseDown) {
    if (event.button != 1) {
      if (auto* tabs = dynamic_cast<TabWidget*>(widgetAt(point))) {
        return tabs->handleEvent(event);
      }

      return false;
    }

    if (!contentsRect().contains(point)) {
      focus.handleEvent({.type = FocusLost});
      if (auto* active = focus.current()) {
        active->setFocused(false);
      }

      return false;
    }

    if (focus.handleEvent(event)) {
      return true;
    }

    if (auto* tabs = dynamic_cast<TabWidget*>(focus.current())) {
      return tabs->handleEvent(event);
    }

    if (auto* tree = dynamic_cast<TreeView*>(focus.current())) {
      return tree->handleEvent(event);
    }

    m_pressed = focus.current();
    if (!m_pressed) {
      return false;
    }

    if (m_pressed != widgetAt(point)) {
      m_pressed->setFocused(false);
      m_pressed = nullptr;
      return false;
    }

    m_pressed->setPressed(true);
    if (auto* slider = dynamic_cast<AbstractSlider*>(m_pressed)) {
      slider->setValueFromPoint(point);
    }

    return true;
  }

  if (key == MouseUp && event.button == 1 && m_pressed) {
    auto* control = std::exchange(m_pressed, nullptr);
    control->setPressed(false);
    if (control != focus.current()) {
      return true;
    }

    if (auto* button = dynamic_cast<AbstractButton*>(control); button && widgetAt(point) == button) {
      button->click();
    } else if (auto* spin = dynamic_cast<SpinBox*>(control)) {
      spin->handleClick(point);
    } else if (auto* spin = dynamic_cast<DoubleSpinBox*>(control)) {
      spin->handleClick(point);
    } else if (auto* slider = dynamic_cast<AbstractSlider*>(control)) {
      slider->setValueFromPoint(point);
    }

    return true;
  }

  return focus.handleEvent(event);
}

} // namespace glacier
