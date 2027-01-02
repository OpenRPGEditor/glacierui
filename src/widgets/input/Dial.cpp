#include "glacier/widgets/input/Dial.hpp"
#include "../core/Indicators.hpp"
#include "glacier/util/Math.hpp"
#include <array>
#include <cmath>
#include <format>
#include <numbers>

namespace glacier {
// Dial design credit goes to Simon Altschuler and the imgui-knobs contributors.
// https://github.com/altschuler/imgui-knobs (MIT). See THIRD_PARTY_NOTICES.md.
constexpr float gkSweep = std::numbers::pi_v<float> * .75F;

void Dial::setValueFromPoint(Vec2 point) {
  const auto d = point - util::rectCenter(geometry());
  if (util::lengthSqr(d) > 1.f) {
    setValue(util::lerp(m_min, m_max, (std::atan2(d.x, -d.y) + gkSweep) / (2 * gkSweep)));
  }
}

void Dial::paintFocus(render::Renderer& renderer, const Theme& theme) {
  const auto center = util::rectCenter(geometry());
  const float radius = util::min(geometry().width, geometry().height) * .5f;
  if (radius >= 6) {
    renderer.drawRectBorder({center.x - radius, center.y - radius, 2 * radius, 2 * radius}, theme.palette.accent, 1.5f, radius);
  }
}

std::optional<float> Dial::connectionRadius() const noexcept {
  const float radius = util::min(geometry().width, geometry().height) * .5f - 4;
  return radius >= 3 ? radius : 0.f;
}

void Dial::paint(render::Renderer& renderer, const Theme& theme) {
  const auto& p = theme.palette;
  const auto g = geometry();
  const float r = *connectionRadius();
  if (r < 3) {
    return;
  }

  const bool held = isEnabled() && isPressed();
  const auto rim = held ? p.focusBorder.value_or(p.accent) : isHovered() ? p.hoverBorder.value_or(p.textSecondary) : p.border;
  const auto style = animatedStyle(renderer, theme, "Dial", {p.accent, held ? p.surfaceActive : isHovered() ? p.surfaceHover : p.surface, rim, held ? 2.f : 1.f, r});
  const Vec2 c = util::rectCenter(g);
  renderer.drawRect({c.x - r, c.y - r, 2 * r, 2 * r}, style.background, style.border, style.radius, style.borderWidth);
  auto ray = [&](float t, float length) {
    const float angle = ((2 * t) - 1) * gkSweep;
    return c + Vec2{std::sin(angle) * length, -std::cos(angle) * length};
  };

  const float thickness = util::clamp(r * .09f, 1.f, 4.f);
  auto arc = [&](float start, float end, float radius, float width, Color color) {
    if (end <= start) {
      return;
    }

    const int steps = int(std::ceil(96 * (end - start)));
    std::array<Vec2, 97> path{};
    for (int i = 0; i <= steps; ++i) {
      path[i] = ray(start + (end - start) * i / steps, radius);
    }

    renderer.drawStroke(std::span(path).first(steps + 1), color, width);
    detail::dot(renderer, path.front(), width / 2, color);
    detail::dot(renderer, path[steps], width / 2, color);
  };

  const float value = normalizedValue();
  const auto ink = isEnabled() ? style.foreground : p.textDisabled;
  const auto scale = [&](int divisions, int major, float outer, float inner, bool progressive) {
    for (int i = 0; i <= divisions; ++i) {
      const float position = float(i) / divisions;
      const bool large = i % major == 0;
      const float length = large ? inner : (inner + outer) * .5f;
      renderer.drawLine(ray(position, r * length), ray(position, r * outer), progressive && position <= value ? ink : style.border, large ? 2.f : 1.f);
    }
  };

  const auto disk = [&](float radius) {
    return Rect{c.x - radius, c.y - radius, 2 * radius, 2 * radius};
  };

  const auto readout = [&](float radius) {
    const auto text = std::format("{:.4g}", this->value());
    const auto size = renderer.measureText(text);
    if (size.width <= 1.6f * radius && size.height <= radius * 1.4f) {
      renderer.drawCenteredText(disk(radius), text, isEnabled() ? p.textPrimary : p.textDisabled);
    }
  };

  switch (m_style) {
  case Style::Volume: {
    scale(r > 32 ? 40 : 20, 5, .95f, .79f, true);
    const float knob = .72f * r;
    renderer.drawDropShadow(disk(knob), knob);
    renderer.drawVerticalGradient(disk(knob), util::colorLerp(style.background, p.textPrimary, .22f), p.base, knob);
    renderer.drawRectBorderGradient(disk(knob), p.textSecondary, style.border, 1, knob);
    if (r >= 28) {
      for (int i = 0; i < 48; ++i) {
        const float t = value + i / 36.f;
        renderer.drawLine(ray(t, .63f * r), ray(t, .70f * r), style.border, 1);
      }
    }

    const float cap = r * .6f;
    renderer.drawVerticalGradient(disk(cap), style.background, p.base, cap);
    renderer.drawLine(ray(value, r * .25f), ray(value, r * .57f), ink, thickness);
    detail::dot(renderer, ray(value, r * .84f), thickness * .68f, ink);
    return;
  }
  case Style::Ring:
    arc(0, 1, r * .8f, r * .16f, style.border);
    arc(0, value, r * .8f, r * .16f, ink);
    readout(.65f * r);
    return;
  case Style::Segmented: {
    const int count = r < 30 ? 12 : 24;
    for (int i = 0; i < count; ++i) {
      const float t = (i + .5f) / count;
      renderer.drawLine(ray(t, r * .67f), ray(t, r * .9f), t <= value ? ink : style.border, util::max(1.f, r * 2.45f / count));
    }

    detail::dot(renderer, c, r * .56f, p.base);
    detail::dot(renderer, ray(value, r * .42f), r * .085f, ink);
    return;
  }
  case Style::Needle:
    scale(r > 32 ? 40 : 20, 5, .89f, .67f, true);
    arc(0, 1, r * .92f, 1, style.border);
    renderer.drawLine(ray(value, -r * .22f), ray(value, r * .78f), ink, util::max(1.5f, r * .046f));
    detail::valueMarker(renderer, c, .19f * r, ink, p.base);
    return;
  case Style::Balance:
    arc(0, 1, .78f * r, .105f * r, style.border);
    arc(util::min(.5f, value), util::max(.5f, value), .78f * r, .105f * r, ink);
    renderer.drawLine(ray(.5f, .59f * r), ray(.5f, .93f * r), p.textSecondary, 2);
    detail::valueMarker(renderer, ray(value, .78f * r), .16f * r, ink, p.base);
    readout(.51f * r);
    if (r >= 36) {
      renderer.drawCenteredText({c.x - r * .42f, c.y + r * .42f, r * .84f, r * .44f}, "−   +", p.textSecondary);
    }

    return;
  case Style::Orbit:
    arc(0, 1, .73f * r, 1.5f, style.border);
    detail::dot(renderer, c, .39f * r, p.base);
    detail::dot(renderer, c, .29f * r, util::colorLerp(style.background, ink, value));
    for (int i = 1; i <= 5; ++i) {
      if (value >= i * .04f) {
        detail::dot(renderer, ray(value - i * .04f, r * .73f), r * (.11f - i * .015f), util::colorLerp(ink, style.background, i * .14f));
      }
    }

    detail::dot(renderer, ray(value, .73f * r), .19f * r, ink);
    return;
  case Style::Classic:
    arc(0, 1, r * .74f, thickness, style.border);
    arc(0, value, r * .74f, thickness, ink);
    for (int i = 0; i <= 10; ++i) {
      const float position = i * .1f;
      renderer.drawLine(ray(position, r * .84f), ray(position, r * .94f), position <= value ? ink : style.border, i % 5 == 0 ? 1.8f : 1.f);
    }

    const auto tip = ray(value, r * .74f);
    renderer.drawLine(c, tip, ink, thickness * .8f);
    detail::dot(renderer, c, thickness, ink);
    detail::valueMarker(renderer, tip, thickness * 1.65f, ink, style.background);
    return;
  }
}
} // namespace glacier
