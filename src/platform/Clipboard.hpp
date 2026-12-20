#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace glacier::platform {
struct Clipboard {
  using Types = std::vector<std::string>;
  static bool set(const Types& types, std::string_view data);
  static std::optional<std::string> get(const std::string& type);
  static bool has(const Types& types);
  static bool setText(std::string_view text);
  static std::optional<std::string> text();
};
} // namespace glacier::platform
