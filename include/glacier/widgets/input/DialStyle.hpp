#pragma once

#include <array>
#include <cstddef>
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

inline constexpr std::array<std::string_view, 7> gkDialStyleNames{"classic", "volume", "ring", "segmented", "needle", "balance", "orbit"};

[[nodiscard]] constexpr std::optional<DialStyle> dialStyleFromName(std::string_view name) {
  for (std::size_t index = 0; index < gkDialStyleNames.size(); ++index) {
    if (gkDialStyleNames.at(index) == name) {
      return static_cast<DialStyle>(index);
    }
  }

  return std::nullopt;
}
} // namespace glacier
