#pragma once

#include "glacier/widgets/core/Widget.hpp"

#include <charconv>
#include <cmath>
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
    float minimum{}, maximum{100}, value{}, step{1};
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
  };

  using Creator = std::function<Control(Widget&, const Properties&)>;

  WidgetFactory();
  bool registerType(std::string name, Creator creator, std::string category = "Custom") {
    if (name.empty() || !creator || !m_creators.try_emplace(name, std::move(creator)).second)
      return false;
    m_types.push_back({std::move(name), std::move(category)});
    return true;
  }

  struct Entry {
    std::string name;
    std::string category;
  };

  [[nodiscard]] const auto& types() const noexcept { return m_types; }

  [[nodiscard]] const Creator* find(const std::string& name) const {
    const auto it = m_creators.find(name);
    return it == m_creators.end() ? nullptr : &it->second;
  }

  template <typename T>
  bool registerType(std::string name, std::string category = "Custom") {
    return registerType(
        std::move(name),
        [](Widget& parent, const Properties& p) {
          auto* widget = parent.emplaceChild<T>();
          if constexpr (requires { widget->setText(p.text); })
            widget->setText(p.text);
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
                          widget->setRange(p.minimum, p.maximum);
                          widget->setValue(p.value);
                        }) {
            if (p.minimum > p.maximum || !std::isfinite(p.maximum - p.minimum) || p.value < p.minimum || p.value > p.maximum || p.step <= 0)
              return Control{};
            widget->setRange(p.minimum, p.maximum);
            widget->setValue(p.value);
            if constexpr (requires { widget->setSingleStep(p.step); })
              widget->setSingleStep(p.step);
          }
          return describe(*widget);
        },
        std::move(category));
  }

  template <typename T>
  static Control describe(T& widget) {
    Control result;
    result.widget = &widget;
    if constexpr (requires {
                    widget.setText(std::string{});
                    widget.text();
                  }) {
      result.setText = [&widget](std::string text) { widget.setText(std::move(text)); };
      result.read = [&widget] { return std::string(widget.text()); };
      result.write = [&widget](std::string_view text) {
        widget.setText(std::string(text));
        return true;
      };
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
        result.subscribe = [&widget](auto send) { widget.toggled.connect([send](bool) { send(); }); };
        result.read = [&widget] { return widget.isChecked() ? "true" : "false"; };
        result.write = [&widget](std::string_view value) {
          if (value != "true" && value != "false")
            return false;
          widget.setChecked(value == "true");
          return true;
        };
        return result;
      }
    }
    if constexpr (requires { widget.clicked; }) {
      result.signal = "clicked";
      result.subscribe = [&widget](auto send) { widget.clicked.connect(send); };
    } else if constexpr (requires { widget.textChanged; }) {
      result.signal = "textChanged";
      result.subscribe = [&widget](auto send) { widget.textChanged.connect([send](auto&&...) { send(); }); };
    } else if constexpr (requires {
                           widget.valueChanged;
                           widget.value();
                           widget.setValue(0.f);
                         }) {
      result.numeric = true;
      result.signal = "valueChanged";
      result.subscribe = [&widget](auto send) { widget.valueChanged.connect([send](auto&&...) { send(); }); };
      result.read = [&widget] { return std::format("{}", widget.value()); };
      result.write = [&widget](std::string_view value) {
        if (value.empty())
          return false;
        float number{};
        const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), number);
        if (error != std::errc{} || end != value.data() + value.size() || !std::isfinite(number))
          return false;
        widget.setValue(number);
        return true;
      };
    }
    return result;
  }

private:
  std::vector<Entry> m_types;
  std::unordered_map<std::string, Creator> m_creators;
};
} // namespace glacier
