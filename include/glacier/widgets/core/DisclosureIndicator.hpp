#ifndef GLACIER_WIDGETS_CORE_DISCLOSURE_INDICATOR_HPP
#define GLACIER_WIDGETS_CORE_DISCLOSURE_INDICATOR_HPP

#include "glacier/core/Transition.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/util/Utilities.hpp"

#include <array>
#include <cmath>
#include <numbers>

namespace glacier {
// The pointer target belongs to the host row. Its center is also the fixed
// pivot, including when a transition reverses between frames.
class DisclosureIndicator final {
public:
  [[nodiscard]] static std::array<Vec2, 3> path(Rect target, bool rtl, float openness) {
    const auto center = util::rectCenter(target);
    const float half = util::min(4.5F, util::min(target.width, target.height) * .3F);
    const float angle = util::saturate(openness) * std::numbers::pi_v<float> * .5F;
    const float across = std::cos(angle);
    const float down = std::sin(angle);
    const float direction = rtl ? -1.0F : 1.0F;
    const auto point = [&](float along, float normal) {
      const float horizontal = (along * across) - (normal * down);
      const float vertical = (along * down) + (normal * across);
      return Vec2{.x = center.x + (direction * horizontal), .y = center.y + vertical};
    };

    return {point(-half * .5F, -half), point(half * .5F, 0), point(-half * .5F, half)};
  }

  float sample(bool expanded, FrameClock::time_point time, float durationMs) {
    return m_motion.sample(expanded ? 1.0F : 0.0F, time, durationMs);
  }

  void paint(render::Renderer& renderer, Rect target, Color ink, bool rtl, bool expanded) {
    const auto openness = sample(expanded, renderer.frameTime(), renderer.transitionMs());
    const auto points = path(target, rtl, openness);
    renderer.drawStroke(points, ink, 1.8F);
  }

private:
  Transition<float> m_motion;
};
} // namespace glacier

#endif
