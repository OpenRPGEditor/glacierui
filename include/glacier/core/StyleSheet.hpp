#pragma once

#include "glacier/core/Types.hpp"

#include "glacier/core/CssLexer.hpp"
#include <functional>
#include <memory>
#include <span>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace glacier {

struct ControlStyle {
  Color foreground{};
  Color background{};
  Color border{};
  float borderWidth = 0;
  float radius = 0;
  bool operator==(const ControlStyle&) const noexcept = default;
};

struct StyleState {
  bool hovered = false;
  bool pressed = false;
  bool disabled = false;
  bool focused = false;
  bool checked = false;
};

class Widget;

class StyleSheet {
public:
  using Handler = std::function<void(ControlStyle&)>;
  using Parser = std::function<Handler(std::span<const CssToken>)>;
  void registerProperty(std::string name, Parser parse);
  // Invalid input leaves the previous rules in place.
  bool parse(std::string_view source);

  [[nodiscard]] bool empty() const noexcept {
    return !m_rules;
  }

  void apply(ControlStyle& style, std::string_view type, std::string_view name, StyleState state, const Widget* widget = nullptr) const;

private:
  struct Rule;
  using Properties = std::unordered_map<std::string, Parser>;
  std::shared_ptr<const Properties> m_properties;
  std::shared_ptr<const std::vector<Rule>> m_rules;
};
} // namespace glacier
