#include "glacier/widgets/input/Dial.hpp"
#include "../core/Indicators.hpp"
#include <array>
#include <cmath>
#include <numbers>

namespace glacier {
constexpr float sweep = std::numbers::pi_v<float> * .75f;

void Dial::setValueFromPoint(Vec2 point) {
  const auto d = point - util::rectCenter(geometry());
  if (util::lengthSqr(d) > 1.f) {
    setValue(util::lerp(m_min, m_max, (std::atan2(d.x, -d.y) + sweep) / (2 * sweep)));
  }
}

void Dial::paintFocus(render::Renderer& renderer, const Theme& theme) {
  const auto center = util::rectCenter(geometry());
  const float radius = util::min(geometry().width, geometry().height) * .5f;
  if (radius >= 6) {
    renderer.drawRectBorder({center.x - radius, center.y - radius, 2 * radius, 2 * radius}, theme.palette.accent, 1.5f, radius);
  }
}

void Dial::paint(render::Renderer& renderer, const Theme& theme) {
  const auto& p = theme.palette;
  const auto g = geometry();
  const Vec2 c = util::rectCenter(g);
  const float r = util::min(g.width, g.height) * .5f - 4;
  if (r < 3) {
    return;
  }
  const auto style = animatedStyle(renderer, theme, "Dial", {p.accent, isHovered() ? p.surfaceHover : p.surface, p.border, 1, r});
  renderer.drawRect({c.x - r, c.y - r, 2 * r, 2 * r}, style.background, style.border, style.radius, style.borderWidth);
  auto ray = [&](float t, float length) {
    const float angle = (2 * t - 1) * sweep;
    return c + Vec2{std::sin(angle) * length, -std::cos(angle) * length};
  };
  const float value = normalizedValue();
  const auto ink = isEnabled() ? style.foreground : p.textDisabled;
  const float thickness = util::clamp(r * .09f, 1.f, 4.f);
  auto arc = [&](float end, Color color) {
    if (end <= 0) {
      return;
    }
    const int steps = int(std::ceil(96 * end));
    std::array<Vec2, 97> path{};
    for (int i = 0; i <= steps; ++i) {
      path[i] = ray(end * i / steps, r * .74f);
    }
    renderer.drawStroke(std::span(path).first(steps + 1), color, thickness);
    detail::dot(renderer, path.front(), thickness / 2, color);
    detail::dot(renderer, path[steps], thickness / 2, color);
  };
  arc(1, style.border);
  arc(value, ink);
  for (int i = 0; i <= 10; ++i) {
    const float position = i * .1f;
    renderer.drawLine(ray(position, r * .84f), ray(position, r * .94f), position <= value ? ink : style.border, i % 5 == 0 ? 1.8f : 1.f);
  }
  const auto tip = ray(value, r * .74f);
  renderer.drawLine(c, tip, ink, thickness * .8f);
  detail::dot(renderer, c, thickness, ink);
  detail::valueMarker(renderer, tip, thickness * 1.65f, ink, style.background);
}
} // namespace glacier
