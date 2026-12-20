#include "Clipboard.hpp"

namespace glacier::platform {
bool Clipboard::set(const Types&, std::string_view) {
  return false;
}

std::optional<std::string> Clipboard::get(const std::string&) {
  return std::nullopt;
}

bool Clipboard::has(const Types&) {
  return false;
}

bool Clipboard::setText(std::string_view) {
  return false;
}

std::optional<std::string> Clipboard::text() {
  return std::nullopt;
}
} // namespace glacier::platform
