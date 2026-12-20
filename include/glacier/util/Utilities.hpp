#pragma once

#include "glacier/core/Types.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace glacier::util {

[[nodiscard]] constexpr Vec2 add(const Vec2& a, const Vec2& b) noexcept {
  return {a.x + b.x, a.y + b.y};
}

[[nodiscard]] constexpr Vec2 sub(const Vec2& a, const Vec2& b) noexcept {
  return {a.x - b.x, a.y - b.y};
}

[[nodiscard]] constexpr Vec2 mul(const Vec2& a, float s) noexcept {
  return {a.x * s, a.y * s};
}

[[nodiscard]] constexpr Vec2 mul(const Vec2& a, const Vec2& b) noexcept {
  return {a.x * b.x, a.y * b.y};
}

[[nodiscard]] constexpr Vec2 div(const Vec2& a, float s) noexcept {
  return {a.x / s, a.y / s};
}

[[nodiscard]] constexpr Vec2 minVec2(const Vec2& a, const Vec2& b) noexcept {
  return {min(a.x, b.x), min(a.y, b.y)};
}

[[nodiscard]] constexpr Vec2 maxVec2(const Vec2& a, const Vec2& b) noexcept {
  return {max(a.x, b.x), max(a.y, b.y)};
}

[[nodiscard]] constexpr Vec2 clampVec2(const Vec2& v, const Vec2& mn, const Vec2& mx) noexcept {
  return {clamp(v.x, mn.x, mx.x), clamp(v.y, mn.y, mx.y)};
}

[[nodiscard]] constexpr Vec2 lerpVec2(const Vec2& a, const Vec2& b, float t) noexcept {
  return {lerp(a.x, b.x, t), lerp(a.y, b.y, t)};
}

[[nodiscard]] inline Vec2 floorVec2(const Vec2& v) noexcept {
  return {floor(v.x), floor(v.y)};
}

[[nodiscard]] inline Vec2 roundVec2(const Vec2& v) noexcept {
  return {round(v.x), round(v.y)};
}

[[nodiscard]] constexpr float dot(const Vec2& a, const Vec2& b) noexcept {
  return a.x * b.x + a.y * b.y;
}

[[nodiscard]] constexpr float lengthSqr(const Vec2& v) noexcept {
  return v.x * v.x + v.y * v.y;
}

[[nodiscard]] inline float length(const Vec2& v) noexcept {
  return std::sqrt(lengthSqr(v));
}

[[nodiscard]] inline float invLength(const Vec2& v, float failValue = 0.0f) noexcept {
  const float d = lengthSqr(v);
  if (d > 0.0f) {
    return 1.0f / std::sqrt(d);
  }

  return failValue;
}

[[nodiscard]] constexpr Vec2 rotate(const Vec2& v, float cosA, float sinA) noexcept {
  return {v.x * cosA - v.y * sinA, v.x * sinA + v.y * cosA};
}

[[nodiscard]] constexpr Rect rectFromMinMax(const Vec2& minP, const Vec2& maxP) noexcept {
  return {minP.x, minP.y, max(0.0f, maxP.x - minP.x), max(0.0f, maxP.y - minP.y)};
}

[[nodiscard]] constexpr Vec2 rectCenter(const Rect& r) noexcept {
  return {r.x + r.width * 0.5f, r.y + r.height * 0.5f};
}

[[nodiscard]] constexpr Size rectSize(const Rect& r) noexcept {
  return {r.width, r.height};
}

[[nodiscard]] constexpr float rectArea(const Rect& r) noexcept {
  return max(0.0f, r.width) * max(0.0f, r.height);
}

[[nodiscard]] constexpr Rect rectExpand(const Rect& r, float amount) noexcept {
  return {
      r.x - amount,
      r.y - amount,
      max(0.0f, r.width + amount * 2.0f),
      max(0.0f, r.height + amount * 2.0f),
  };
}

[[nodiscard]] constexpr Rect rectExpandVec2(const Rect& r, const Vec2& amount) noexcept {
  return {
      r.x - amount.x,
      r.y - amount.y,
      max(0.0f, r.width + amount.x * 2.0f),
      max(0.0f, r.height + amount.y * 2.0f),
  };
}

[[nodiscard]] constexpr Rect rectInset(const Rect& r, const Margins& m) noexcept {
  return {
      r.x + m.left,
      r.y + m.top,
      max(0.0f, r.width - m.horizontal()),
      max(0.0f, r.height - m.vertical()),
  };
}

[[nodiscard]] constexpr Rect rectTranslate(const Rect& r, const Vec2& delta) noexcept {
  return {r.x + delta.x, r.y + delta.y, r.width, r.height};
}

[[nodiscard]] constexpr Rect rectClipWith(const Rect& a, const Rect& b) noexcept {
  const float minX = max(a.x, b.x);
  const float minY = max(a.y, b.y);
  const float maxX = min(a.right(), b.right());
  const float maxY = min(a.bottom(), b.bottom());
  return rectFromMinMax({minX, minY}, {maxX, maxY});
}

[[nodiscard]] constexpr bool rectOverlaps(const Rect& a, const Rect& b) noexcept {
  return a.y < b.bottom() && a.bottom() > b.y && a.x < b.right() && a.right() > b.x;
}

[[nodiscard]] constexpr bool rectContainsPoint(const Rect& r, const Vec2& p) noexcept {
  return p.x >= r.x && p.y >= r.y && p.x <= r.right() && p.y <= r.bottom();
}

[[nodiscard]] constexpr bool rectContainsRect(const Rect& outer, const Rect& inner) noexcept {
  return inner.x >= outer.x && inner.y >= outer.y && inner.right() <= outer.right() && inner.bottom() <= outer.bottom();
}

[[nodiscard]] inline Rect rectFloor(const Rect& r) noexcept {
  const Vec2 mn = floorVec2({r.x, r.y});
  const Vec2 mx = floorVec2({r.right(), r.bottom()});
  return rectFromMinMax(mn, mx);
}

[[nodiscard]] inline Rect rectRound(const Rect& r) noexcept {
  const Vec2 mn = roundVec2({r.x, r.y});
  const Vec2 mx = roundVec2({r.right(), r.bottom()});
  return rectFromMinMax(mn, mx);
}

[[nodiscard]] constexpr Vec2 rectClampPoint(const Rect& r, const Vec2& p) noexcept {
  return clampVec2(p, {r.x, r.y}, {r.right(), r.bottom()});
}

[[nodiscard]] constexpr Vec2 centerTextInRect(const Rect& r, const Size& textSize, float minPadX = 0.0f, float minPadY = 0.0f) noexcept {
  const Vec2 c = rectCenter(r);
  const float x = max(r.x + minPadX, c.x - textSize.width * 0.5f);
  const float y = max(r.y + minPadY, c.y - textSize.height * 0.5f);
  return {x, y};
}

[[nodiscard]] constexpr std::pair<Rect, Rect> rectSplitHorizontal(const Rect& r, float leftWidth, float gap = 0.0f) noexcept {
  const float clampedLeft = clamp(leftWidth, 0.0f, r.width);
  const Rect left{r.x, r.y, clampedLeft, r.height};
  const float rightX = r.x + clampedLeft + gap;
  const Rect right{rightX, r.y, max(0.0f, r.right() - rightX), r.height};
  return {left, right};
}

[[nodiscard]] constexpr std::pair<Rect, Rect> rectSplitVertical(const Rect& r, float topHeight, float gap = 0.0f) noexcept {
  const float clampedTop = clamp(topHeight, 0.0f, r.height);
  const Rect top{r.x, r.y, r.width, clampedTop};
  const float botY = r.y + clampedTop + gap;
  const Rect bottom{r.x, botY, r.width, max(0.0f, r.bottom() - botY)};
  return {top, bottom};
}

[[nodiscard]] std::uint32_t hashString(std::string_view text, std::uint32_t seed = 0) noexcept;

[[nodiscard]] std::uint32_t packColorABGR32(const Color& color) noexcept;
[[nodiscard]] Color unpackColorABGR32(std::uint32_t packed) noexcept;

[[nodiscard]] constexpr Color colorLerp(const Color& a, const Color& b, float t) noexcept {
  const float u = saturate(t);
  return Color::rgba(lerp(a.r, b.r, u), lerp(a.g, b.g, u), lerp(a.b, b.b, u), lerp(a.a, b.a, u));
}

[[nodiscard]] constexpr Color colorWithAlpha(const Color& c, float alpha) noexcept {
  return Color::rgba(c.r, c.g, c.b, saturate(alpha));
}

[[nodiscard]] float colorRelativeLuminance(const Color& c) noexcept;
[[nodiscard]] float colorContrastRatio(const Color& fg, const Color& bg) noexcept;
void colorRGBtoHSV(float r, float g, float b, float& outH, float& outS, float& outV) noexcept;
void colorHSVtoRGB(float h, float s, float v, float& outR, float& outG, float& outB) noexcept;

class TextFilter {
public:
  TextFilter() = default;
  explicit TextFilter(std::string pattern);

  void setPattern(std::string pattern);

  [[nodiscard]] std::string_view pattern() const noexcept {
    return m_pattern;
  }

  [[nodiscard]] bool passFilter(std::string_view text) const;

  void clear() {
    m_pattern.clear();
  }

private:
  std::string m_pattern;
};

} // namespace glacier::util
