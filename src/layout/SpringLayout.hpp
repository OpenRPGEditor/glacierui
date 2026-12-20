#pragma once

#include "glacier/layout/Spring.hpp"
#include <span>

namespace glacier::detail {
struct Placement {
  Widget* widget;
  Rect rect;
  Spring* spring{};
  bool horizontal{};
  bool arranged{};
};

void arrangeSprings(std::span<Placement> items, Rect area);
void arrangeSprings(Widget& owner);
} // namespace glacier::detail
