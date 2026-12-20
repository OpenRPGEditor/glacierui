#pragma once

#include <array>
#include <optional>
#include <string_view>

namespace glacier {
enum class DialStyle {
  Classic,
  Volume,
  Ring,
  Segmented,
  Needle,
  Balance,
  Orbit
};

inline constexpr std::array<std::string_view, 7> dialStyleNames{"classic", "volume", "ring", "segmented", "needle", "balance", "orbit"};

[[nodiscard]] constexpr std::optional<DialStyle> dialStyleFromName(std::string_view name) {
  for (std::size_t i = 0; i < dialStyleNames.size(); ++i) {
    if (dialStyleNames[i] == name) {
      return static_cast<DialStyle>(i);
    }
  }

  return std::nullopt;
}
} // namespace glacier
