#ifndef GLACIER_CORE_LAYOUT_DIRECTION_HPP
#define GLACIER_CORE_LAYOUT_DIRECTION_HPP

#include "glacier/core/Types.hpp"

#include <cstdint>
#include <string_view>

namespace glacier {
// Layout order is independent of the writing direction of individual strings.
enum class LayoutDirection : std::uint8_t {
  Auto,
  LeftToRight,
  RightToLeft,
};

[[nodiscard]] LayoutDirection localeDirection(std::string_view locale) noexcept;
[[nodiscard]] LayoutDirection layoutDirection() noexcept;
void setLayoutDirection(LayoutDirection direction);

[[nodiscard]] inline bool isRightToLeft() noexcept {
  return layoutDirection() == LayoutDirection::RightToLeft;
}

[[nodiscard]] constexpr Alignment visualAlignment(Alignment logical, bool rtl) noexcept {
  if (rtl) {
    if (logical == Alignment::Leading) {
      return Alignment::Trailing;
    }

    if (logical == Alignment::Trailing) {
      return Alignment::Leading;
    }
  }

  return logical;
}

// Both functions are involutions. Use the same bounds for placing a control
// and mapping pointer positions back into its logical coordinate system.
[[nodiscard]] constexpr Rect visualRect(Rect logical, Rect bounds, bool rtl) noexcept {
  if (rtl) {
    logical.x = bounds.x + (bounds.right() - logical.right());
  }

  return logical;
}

[[nodiscard]] constexpr Vec2 visualPoint(Vec2 point, Rect bounds, bool rtl) noexcept {
  if (rtl) {
    point.x = bounds.x + (bounds.right() - point.x);
  }

  return point;
}
} // namespace glacier

#endif
