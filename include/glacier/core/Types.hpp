#pragma once

#include "glacier/util/Math.hpp"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>

namespace glacier {

using WidgetId = std::uint64_t;

struct Vec2 {
  float x = 0.0f;
  float y = 0.0f;

  constexpr Vec2 operator+(const Vec2& rhs) const noexcept {
    return {x + rhs.x, y + rhs.y};
  }

  constexpr Vec2 operator-(const Vec2& rhs) const noexcept {
    return {x - rhs.x, y - rhs.y};
  }

  constexpr bool operator==(const Vec2& rhs) const noexcept = default;
};

struct Size {
  float width = 0.0f;
  float height = 0.0f;

  constexpr Size expandedTo(const Size& other) const noexcept {
    return {util::max(width, other.width), util::max(height, other.height)};
  }

  constexpr Size boundedTo(const Size& other) const noexcept {
    return {util::min(width, other.width), util::min(height, other.height)};
  }

  constexpr bool operator==(const Size& rhs) const noexcept = default;
};

[[nodiscard]] Size measureDefaultText(std::string_view text);

struct Margins {
  float left = 0.0f;
  float top = 0.0f;
  float right = 0.0f;
  float bottom = 0.0f;

  static constexpr Margins uniform(float value) noexcept {
    return {value, value, value, value};
  }

  constexpr float horizontal() const noexcept {
    return left + right;
  }

  constexpr float vertical() const noexcept {
    return top + bottom;
  }

  constexpr bool operator==(const Margins& rhs) const noexcept = default;
};

struct Rect {
  float x = 0.0f;
  float y = 0.0f;
  float width = 0.0f;
  float height = 0.0f;

  constexpr float right() const noexcept {
    return x + width;
  }

  constexpr float bottom() const noexcept {
    return y + height;
  }

  constexpr Vec2 pos() const noexcept {
    return {x, y};
  }

  constexpr Size size() const noexcept {
    return {width, height};
  }

  constexpr bool contains(const Vec2& p) const noexcept {
    return p.x >= x && p.x <= right() && p.y >= y && p.y <= bottom();
  }

  constexpr Rect inset(const Margins& m) const noexcept {
    return {
        x + m.left,
        y + m.top,
        util::max(0.0f, width - m.horizontal()),
        util::max(0.0f, height - m.vertical()),
    };
  }

  constexpr bool operator==(const Rect& rhs) const noexcept = default;
};

struct Color {
  float r = 1.0f;
  float g = 1.0f;
  float b = 1.0f;
  float a = 1.0f;

  static constexpr Color rgba(float r, float g, float b, float a = 1.0f) noexcept {
    return {r, g, b, a};
  }

  static constexpr Color fromHex(std::uint32_t hex, float alpha = 1.0f) noexcept {
    return {
        static_cast<float>((hex >> 16) & 0xFF) / 255.0f,
        static_cast<float>((hex >> 8) & 0xFF) / 255.0f,
        static_cast<float>(hex & 0xFF) / 255.0f,
        alpha,
    };
  }

  constexpr std::uint32_t toABGR32() const noexcept {
    const auto toByte = [](float c) -> std::uint32_t {
      const float clamped = util::clamp(c, 0.0f, 1.0f);
      return static_cast<std::uint32_t>(clamped * 255.0f + 0.5f);
    };

    return (toByte(a) << 24) | (toByte(b) << 16) | (toByte(g) << 8) | toByte(r);
  }

  constexpr bool operator==(const Color& rhs) const noexcept = default;
};

enum class Orientation : std::uint8_t {
  Horizontal,
  Vertical,
};

enum class Alignment : std::uint8_t {
  Leading,
  Center,
  Trailing,
  Stretch,
};

} // namespace glacier
