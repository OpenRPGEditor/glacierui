#pragma once

#include <bit>
#include <cmath>
#include <limits>
#include <utility>

namespace glacier::util {
template <typename T>
[[nodiscard]] constexpr T min(T lhs, T rhs) noexcept {
  return lhs < rhs ? lhs : rhs;
}

template <typename T>
[[nodiscard]] constexpr T max(T lhs, T rhs) noexcept {
  return lhs >= rhs ? lhs : rhs;
}

template <typename T>
[[nodiscard]] constexpr T clamp(T v, T mn, T mx) noexcept {
  return (v < mn) ? mn : (v > mx) ? mx : v;
}

template <typename T>
[[nodiscard]] constexpr T abs(T x) noexcept {
  return x < T{0} ? -x : x;
}

template <typename T>
constexpr void swap(T& a, T& b) noexcept {
  T tmp = a;
  a = b;
  b = tmp;
}

[[nodiscard]] constexpr float saturate(float f) noexcept {
  return (f < 0.0f) ? 0.0f : (f > 1.0f) ? 1.0f : f;
}

template <typename T>
[[nodiscard]] constexpr T lerp(T a, T b, float t) noexcept {
  return static_cast<T>(a + (b - a) * t);
}

[[nodiscard]] constexpr float invLerp(float a, float b, float value) noexcept {
  const float span = b - a;
  if (abs(span) <= 1e-6f) {
    return 0.0f;
  }

  return saturate((value - a) / span);
}

[[nodiscard]] constexpr float linearSweep(float current, float target, float speed) noexcept {
  if (current < target) {
    return min(current + speed, target);
  }

  if (current > target) {
    return max(current - speed, target);
  }

  return current;
}

[[nodiscard]] inline float floor(float f) noexcept {
  return std::floor(f);
}

[[nodiscard]] inline float ceil(float f) noexcept {
  return std::ceil(f);
}

[[nodiscard]] inline float round(float f) noexcept {
  return std::floor(f + 0.5f);
}

[[nodiscard]] constexpr bool isPowerOfTwo(int v) noexcept {
  return v > 0 && std::has_single_bit(static_cast<unsigned>(v));
}

[[nodiscard]] constexpr int upperPowerOfTwo(int v) noexcept {
  if (v <= 0 || v > (std::numeric_limits<int>::max() / 2 + 1)) {
    return 0;
  }

  return static_cast<int>(std::bit_ceil(static_cast<unsigned>(v)));
}

} // namespace glacier::util
