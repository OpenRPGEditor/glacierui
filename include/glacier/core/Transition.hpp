#pragma once

#include "glacier/util/Utilities.hpp"

#include <chrono>

namespace glacier {

using FrameClock = std::chrono::steady_clock;

// Sample once per frame. A new target starts at the current interpolated value.
template <typename T>
class Transition {
public:
  template <typename Blend>
  T sample(T target, FrameClock::time_point now, float milliseconds, Blend blend) {
    if (!m_initialized || !(milliseconds > 0.f) || now < m_start) {
      m_initialized = true;
      m_from = m_target = target;
      m_start = now;
      return target;
    }

    const float elapsed = std::chrono::duration<float, std::milli>(now - m_start).count();
    const float t = util::saturate(elapsed / milliseconds);
    const T current = t >= 1.f || m_from == m_target ? m_target : blend(m_from, m_target, t * t * (3.f - 2.f * t));
    if (target != m_target) {
      m_from = current;
      m_target = target;
      m_start = now;
    }

    return current;
  }

  T sample(T target, FrameClock::time_point now, float milliseconds) {
    return sample(target, now, milliseconds, [](T a, T b, float t) {
      return util::lerp(a, b, t);
    });
  }

private:
  T m_from{};
  T m_target{};
  FrameClock::time_point m_start{};
  bool m_initialized = false;
};
} // namespace glacier
