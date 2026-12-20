#pragma once

#include "glacier/widgets/core/Widget.hpp"
#include <cmath>

namespace glacier::detail {
template <typename Spin>
bool spinWheel(Spin& spin, float& remainder, float delta, Vec2 pointer) {
  if (!spin.isVisible() || !spin.isEnabled() || !spin.geometry().contains(pointer) || spin.singleStep() == 0) {
    remainder = 0;
    return false;
  }

  if (!std::isfinite(delta) || delta == 0) {
    return false;
  }

  // Bound the work per input event, even for synthetic wheel input.
  remainder += util::clamp(delta, -128.f, 128.f);
  const int steps = static_cast<int>(remainder);
  remainder -= steps;
  for (int i = 0; i < std::abs(steps); ++i) {
    steps > 0 ? spin.stepUp() : spin.stepDown();
  }

  return true;
}
} // namespace glacier::detail
