#include "glacier/core/Transition.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/widgets/core/DisclosureIndicator.hpp"

#include <chrono>
#include <cmath>
#include <cstdlib>

int main() {
  constexpr glacier::Rect target{.x = 10, .y = 18, .width = 26, .height = 28};
  constexpr auto start = glacier::FrameClock::time_point{};
  glacier::DisclosureIndicator indicator;
  if (indicator.sample(false, start, 100) != 0 || indicator.sample(true, start, 100) != 0) {
    return EXIT_FAILURE;
  }

  const auto midway = start + std::chrono::milliseconds(50);
  if (indicator.sample(true, midway, 100) != .5F || indicator.sample(false, midway, 100) != .5F || indicator.sample(false, start + std::chrono::milliseconds(150), 100) != 0 ||
      indicator.sample(true, start, 0) != 1) {
    return EXIT_FAILURE;
  }

  for (const bool rtl : {false, true}) {
    const auto closed = glacier::DisclosureIndicator::path(target, rtl, 0);
    const auto open = glacier::DisclosureIndicator::path(target, rtl, 1);
    if ((closed.at(1).x < closed.at(0).x) != rtl || closed.at(1).y != 32 || open.at(1).y <= open.at(0).y || open.at(1).x != 23) {
      return EXIT_FAILURE;
    }

    for (const float fraction : {0.F, .25F, .5F, .75F, 1.F}) {
      const auto points = glacier::DisclosureIndicator::path(target, rtl, fraction);
      const float centerX = (points.at(0).x + points.at(2).x + (2 * points.at(1).x)) / 4;
      const float centerY = (points.at(0).y + points.at(2).y + (2 * points.at(1).y)) / 4;
      if (std::abs(centerX - 23) >= .001F || std::abs(centerY - 32) >= .001F) {
        return EXIT_FAILURE;
      }
    }
  }

  return EXIT_SUCCESS;
}
