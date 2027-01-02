#pragma once
#include <concepts>
#include <limits>
#include <memory>

#include "glacier/widgets/containers/LayoutDefinition.hpp"
#include "glacier/widgets/containers/WidgetType.hpp"
#include "glacier/widgets/core/Widget.hpp"

#include <charconv>
#include <cmath>
#include <filesystem>
#include <format>
#include <functional>
#include <optional>
#include <unordered_map>

namespace glacier {

// A factory belongs to one layout. Plugins can register the same name independently.
class WidgetFactory {
public:
  struct Properties {
    std::string text;
    std::string placeholder;
    bool readOnly{};
    std::optional<bool> checked;
    std::optional<bool> tristate;
    std::optional<std::string> checkState;
    float minimum{};
    float maximum{100};
    float value{};
    float step{1};
  };

  struct Control {
    Widget* widget{};
    std::string_view signal;
    std::function<void(std::function<void()>)> subscribe;
    std::function<std::string()> read;
    std::function<bool(std::string_view)> write;
    std::function<void(std::string)> setText;
    bool checkable{};
    bool numeric{};
    bool tristate{};
    std::function<void(std::string)> setPlaceholder;
    // Button captions are independent of checked state and clicks.
    std::function<std::string()> readText;
    std::function<void(std::function<void()>)> subscribeText;
  };

  using PreviewCreator = std::function<std::unique_ptr<Widget>()>;
  using Creator = std::function<Control(Widget&, const Properties&)>;

  WidgetFactory();

  template <class T>
  static constexpr WidgetCapabilities capabilities() {
    WidgetCapabilities info;
    info.text = requires(T& w) {
      w.setText(std::string{});
      w.text();
    };

    info.placeholder = requires(T& w) { w.setPlaceholderText(std::string{}); };
    info.readOnly = requires(T& w) { w.setReadOnly(true); };
    info.clickable = requires(T& w) {
      w.clicked;
      w.click();
    };

    info.checkable = requires(T& w) {
      w.setChecked(true);
      w.isChecked();
    };

    info.tristate = requires(T& w) {
      w.setTristate(true);
      w.checkState();
    };

    info.numeric = requires(T& w) {
      w.setRange(0, 1);
      w.setValue(0);
      w.value();
    };

    info.step = requires(T& w) { w.setSingleStep(1); };
    info.icon = requires(T& w) { w.icon(); };
    info.selection = requires(T& w) { w.selectedRow(); } || requires(T& w) { w.currentIndex(); } || requires(T& w) { w.selectedItem(); };
    info.columns = requires(T& w) { w.columnCount(); };
    info.scrolling = requires(T& w) { w.handleWheel(1, Vec2{}); } || requires(T& w) { w.scrollOffsetY(); } || requires(T& w) { w.scrollOffset(); };
    info.container = requires(T& w) {
      w.contentsRect();
      w.setContentWidget(nullptr);
    } || requires(T& w) { w.setWidgets(nullptr, nullptr); } || requires(T& w) { w.page(0); };
    return info;
  }

  [[nodiscard]] const WidgetDescriptor* descriptor(std::string_view name) const;

  // Register only trusted classes selected by this host. A callback which
  // captures a live form can override local construction, but is never copied
  // into the designer by importNative().
  template <class... T>
  size_t registerNative() {
    return (size_t(registerClass<T>()) + ... + 0u);
  }

  size_t importNative(const WidgetFactory& source);

  [[nodiscard]] static bool isDesignerPreview() noexcept {
    return s_previewDepth != 0;
  }

  bool registerType(std::string name, Creator creator, std::string category = "Custom", std::string baseClass = {}) {
    if (name.empty() || !creator || name == baseClass || m_layouts.contains(name) || !m_creators.try_emplace(name, std::move(creator), std::move(baseClass)).second) {
      return false;
    }

    auto& entry = m_creators.find(name)->second;
    entry.info = {name, category, entry.baseClass.empty() ? "Widget" : entry.baseClass, {}, false, true};
    m_types.push_back({std::move(name), std::move(category)});
    return true;
  }

  // Register before presenting the palette. Each editor owns its inert sample.
  bool setPreviewCreator(const std::string& name, PreviewCreator create) {
    const auto entry = m_creators.find(name);
    if (entry == m_creators.end() || !create) {
      return false;
    }

    entry->second.preview = std::move(create);
    return true;
  }

  [[nodiscard]] const PreviewCreator* previewCreator(const std::string& name) const {
    const auto entry = m_creators.find(name);
    return entry != m_creators.end() && entry->second.preview ? &entry->second.preview : nullptr;
  }

  // Replace construction for this layout only. Keep the palette entry and
  // its original type information, including the fallback for custom widgets.
  bool overrideCreator(std::string_view name, Creator creator) {
    const auto it = m_creators.find(std::string(name));
    if (it == m_creators.end() || !it->second.create || !creator) {
      return false;
    }

    it->second.create = std::move(creator);
    return true;
  }

  // Use the existing palette sample to infer a portable base even if a
  // subclass overrides styleType() or is supplied by a creator callback.
  [[nodiscard]] std::string_view baseClass(std::string_view name, const Widget* sample = nullptr) const {
    const auto it = m_creators.find(std::string(name));
    if (it == m_creators.end()) {
      return findLayout(std::string(name)) ? "Widget" : "";
    }

    if (it->second.builtin) {
      return {};
    }

    if (!it->second.baseClass.empty()) {
      return it->second.baseClass;
    }

    if (sample) {
      for (const auto& entry : m_types) {
        const auto creator = m_creators.find(entry.name);
        if (creator != m_creators.end() && creator->second.matches && creator->second.matches(*sample)) {
          return entry.name;
        }
      }
    }

    return "Widget";
  }

  [[nodiscard]] const LayoutDefinition* findLayout(const std::string& name) const {
    const auto it = m_layouts.find(name);
    return it == m_layouts.end() ? nullptr : &it->second;
  }

  struct Entry {
    std::string name;
    std::string category;
  };

  [[nodiscard]] const auto& types() const noexcept {
    return m_types;
  }

  [[nodiscard]] const Creator* find(const std::string& name) const {
    const auto it = m_creators.find(name);
    return it == m_creators.end() || !it->second.create ? nullptr : &it->second.create;
  }

  template <typename T>
  bool registerType(std::string name, std::string category = "Custom", std::string baseClass = {}) {
    constexpr auto type = nativeType<T>();
    if constexpr (type.has_value()) {
      if (name == type->name) {
        if (category == "Custom") {
          category = type->category;
        }

        if (baseClass.empty()) {
          baseClass = type->baseClass;
        }
      }
    }

    const bool registered = registerType(
        std::move(name),
        [](Widget& parent, const Properties& p) {
          auto* widget = parent.emplaceChild<T>();
          if constexpr (requires { widget->setText(p.text); }) {
            widget->setText(p.text);
          }

          if constexpr (requires {
                          widget->setPlaceholderText(p.placeholder);
                          widget->setReadOnly(false);
                        }) {
            widget->setPlaceholderText(p.placeholder);
            widget->setReadOnly(p.readOnly);
          }

          if constexpr (requires {
                          widget->setChecked(false);
                          widget->setCheckable(true);
                        }) {
            if (p.checked) {
              widget->setCheckable(true);
              widget->setChecked(*p.checked);
            }
          }

          if constexpr (requires {
                          widget->setTristate(true);
                          widget->setCheckState(widget->checkState());
                        }) {
            using State = decltype(widget->checkState());
            if (p.tristate) {
              widget->setTristate(*p.tristate);
            }

            if (p.checkState) {
              if (*p.checkState == "partial" && p.tristate == false) {
                return Control{};
              }

              widget->setCheckState(*p.checkState == "partial" ? State::PartiallyChecked : *p.checkState == "checked" ? State::Checked : State::Unchecked);
            }
          } else if (p.tristate || p.checkState) {
            return Control{};
          }

          if constexpr (requires {
                          widget->setRange(p.minimum, p.maximum);
                          widget->setValue(p.value);
                        }) {
            if (p.minimum > p.maximum || !std::isfinite(p.maximum - p.minimum) || p.value < p.minimum || p.value > p.maximum || p.step <= 0) {
              return Control{};
            }

            if constexpr (requires {
                            { widget->value() } -> std::same_as<int>;
                          }) {
              const auto integer = [](double value) {
                return value >= std::numeric_limits<int>::min() && value <= std::numeric_limits<int>::max() && std::trunc(value) == value;
              };

              if (!integer(p.minimum) || !integer(p.maximum) || !integer(p.value) || !integer(p.step)) {
                return Control{};
              }
            }

            widget->setRange(p.minimum, p.maximum);
            widget->setValue(p.value);
            if constexpr (requires { widget->setSingleStep(p.step); }) {
              widget->setSingleStep(p.step);
            }
          }

          return describe(*widget);
        },
        std::move(category), std::move(baseClass));
    if (registered) {
      auto& reg = m_creators.find(m_types.back().name)->second;
      reg.info.capabilities = capabilities<T>();
      if constexpr (requires {
                      { T::createDesignerPreview() } -> std::convertible_to<std::unique_ptr<Widget>>;
                    }) {
        reg.preview = [] {
          return T::createDesignerPreview();
        };
      }

      if constexpr (type.has_value()) {
        if (reg.info.name == type->name) {
          reg.info.customRendering = type->customRendering;
          reg.install = [](WidgetFactory& target) {
            return target.registerClass<T>();
          };
        }
      }
    }

    if constexpr (!std::same_as<T, Widget>) {
      if (registered && !m_builtinsComplete) {
        m_creators.find(m_types.back().name)->second.matches = [](const Widget& widget) {
          return dynamic_cast<const T*>(&widget) != nullptr;
        };
      }
    }

    return registered;
  }

  template <typename T>
  static Control describe(T& widget) {
    Control result;
    result.widget = &widget;
    if constexpr (requires { widget.setPlaceholderText(std::string{}); }) {
      result.setPlaceholder = [&widget](std::string placeholder) {
        widget.setPlaceholderText(std::move(placeholder));
      };
    }

    if constexpr (requires {
                    widget.setText(std::string{});
                    widget.text();
                  }) {
      result.setText = [&widget](std::string text) {
        widget.setText(std::move(text));
      };

      result.read = [&widget] {
        return std::string(widget.text());
      };

      result.readText = result.read;
      if constexpr (requires { widget.textChanged; }) {
        result.subscribeText = [&widget](auto send) {
          widget.textChanged.connect([send](auto&&...) {
            send();
          });
        };
      }

      result.write = [&widget](std::string_view text) {
        widget.setText(std::string(text));
        return true;
      };
    }

    if constexpr (requires {
                    widget.isTristate();
                    widget.checkStateChanged;
                    widget.setCheckState(widget.checkState());
                  }) {
      if (widget.isTristate()) {
        using State = decltype(widget.checkState());
        result.checkable = true;
        result.tristate = true;
        result.signal = "checkStateChanged";
        result.subscribe = [&widget](auto send) {
          widget.checkStateChanged.connect([send](State) {
            send();
          });
        };

        result.read = [&widget] {
          const auto state = widget.checkState();
          return state == State::PartiallyChecked ? "partial" : state == State::Checked ? "true" : "false";
        };

        result.write = [&widget](std::string_view value) {
          if (value != "false" && value != "partial" && value != "true") {
            return false;
          }

          widget.setCheckState(value == "partial" ? State::PartiallyChecked : value == "true" ? State::Checked : State::Unchecked);
          return true;
        };

        return result;
      }
    }

    if constexpr (requires {
                    widget.isCheckable();
                    widget.toggled;
                    widget.setChecked(false);
                    widget.isChecked();
                  }) {
      if (widget.isCheckable()) {
        result.checkable = true;
        result.signal = "toggled";
        result.subscribe = [&widget](auto send) {
          widget.toggled.connect([send](bool) {
            send();
          });
        };

        result.read = [&widget] {
          return widget.isChecked() ? "true" : "false";
        };

        result.write = [&widget](std::string_view value) {
          if (value != "true" && value != "false") {
            return false;
          }

          widget.setChecked(value == "true");
          return true;
        };

        return result;
      }
    }

    if constexpr (requires { widget.clicked; }) {
      result.signal = "clicked";
      result.subscribe = [&widget](auto send) {
        widget.clicked.connect([send](auto&&...) {
          send();
        });
      };
    } else if constexpr (requires { widget.textChanged; }) {
      result.signal = "textChanged";
      result.subscribe = [&widget](auto send) {
        widget.textChanged.connect([send](auto&&...) {
          send();
        });
      };
    } else if constexpr (requires {
                           widget.valueChanged;
                           widget.value();
                           widget.setValue(0.f);
                         }) {
      result.numeric = true;
      result.signal = "valueChanged";
      result.subscribe = [&widget](auto send) {
        widget.valueChanged.connect([send](auto&&...) {
          send();
        });
      };

      result.read = [&widget] {
        return std::format("{}", widget.value());
      };

      result.write = [&widget](std::string_view value) {
        if (value.empty()) {
          return false;
        }

        using Value = decltype(widget.value());
        // A numeric wire may carry a fractional value from a slider or dial.
        std::conditional_t<std::same_as<Value, int>, double, Value> number{};
        const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), number);
        if (error != std::errc{} || end != value.data() + value.size() || !std::isfinite(number)) {
          return false;
        }

        if constexpr (std::same_as<Value, int>) {
          number = std::round(number);
          if (number < std::numeric_limits<int>::min() || number > std::numeric_limits<int>::max()) {
            return false;
          }
        }

        widget.setValue(static_cast<Value>(number));
        return true;
      };
    }

    return result;
  }

  // Relative text paths need an explicit root. An empty or invalid path
  // revokes that grant. Packaged resources remain available independently.
  bool setTextDirectory(const std::filesystem::path& directory);

  [[nodiscard]] const std::filesystem::path& textDirectory() const noexcept {
    return m_textDirectory;
  }

private:
  std::filesystem::path m_textDirectory;
  friend class JsonLayout;
  friend class LayoutEditor;
  // Constructors of composite controls can load nested forms. Suppress
  // registration as live application windows only during this scoped load.
  static inline thread_local unsigned s_previewDepth{};

  struct PreviewScope {
    PreviewScope() {
      ++s_previewDepth;
    }

    ~PreviewScope() {
      --s_previewDepth;
    }
  };

  template <class T>
  [[nodiscard]] static consteval std::optional<WidgetType> nativeType() {
    if constexpr (requires {
                    { &T::skDesignerType } -> std::convertible_to<const WidgetType*>;
                  }) {
      return T::skDesignerType;
    } else if constexpr (requires {
                           { &T::DESIGNER_TYPE } -> std::convertible_to<const WidgetType*>;
                         }) {
      // Third-party widgets may still publish the previous spelling.
      return T::DESIGNER_TYPE;
    } else if constexpr (requires {
                           { &T::designerType } -> std::convertible_to<const WidgetType*>;
                         }) {
      // Accept native widgets built against the original registration contract.
      return T::designerType;
    } else {
      return std::nullopt;
    }
  }

  template <class T>
  bool registerClass() {
    constexpr auto type = nativeType<T>();
    static_assert(type.has_value(), "Native widgets must declare a static constexpr WidgetType skDesignerType");
    return registerType<T>(std::string(type->name), std::string(type->category), std::string(type->baseClass));
  }

  struct Registration {
    Creator create;
    std::string baseClass;
    bool builtin{};
    bool (*matches)(const Widget&){};
    WidgetDescriptor info{};
    bool (*install)(WidgetFactory&){};
    PreviewCreator preview;
  };

  void finishBuiltins() {
    for (auto& [name, registration] : m_creators) {
      registration.builtin = true;
      auto& info = registration.info;
      if (name == "Widget") {
        info.baseClass.clear();
      }

      if (name == "PushButton" || name == "CheckBox" || name == "RadioButton") {
        info.baseClass = "AbstractButton";
      }

      if (name == "Slider" || name == "Dial" || name == "ScrollBar") {
        info.baseClass = "AbstractSlider";
      }

      if (name == "ListWidget") {
        info.baseClass = "TableView";
      }

      if (name == "HeaderedGroupBox") {
        info.baseClass = "GroupBox";
      }

      if (name == "GroupBox" || name == "HeaderedGroupBox" || name == "Viewport") {
        info.capabilities.container = true;
      }
    }

    m_builtinsComplete = true;
  }

  bool registerLayout(std::string name, const LayoutDefinition& definition, std::string category) {
    if (name.empty() || m_creators.contains(name) || !m_layouts.try_emplace(name, definition).second) {
      return false;
    }

    m_creators[name].info = {name, category, "Widget", {.container = true}, false, true};
    m_types.push_back({std::move(name), std::move(category)});
    return true;
  }

  std::unordered_map<std::string, LayoutDefinition> m_layouts;
  std::vector<Entry> m_types;
  std::unordered_map<std::string, Registration> m_creators;
  bool m_builtinsComplete{};
};
} // namespace glacier
