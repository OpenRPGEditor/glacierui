#pragma once
#include "glacier/core/Theme.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Utilities.hpp"

namespace glacier::detail {
inline void dot(render::Renderer& renderer, Vec2 center, float radius, Color color) {
  renderer.drawRectFilled({center.x - radius, center.y - radius, 2 * radius, 2 * radius}, color, radius);
}

inline void valueMarker(render::Renderer& renderer, Vec2 center, float radius, Color accent, Color background) {
  dot(renderer, center, radius, background);
  dot(renderer, center, radius * .77f, accent);
  dot(renderer, center, radius * .33f, background);
}

inline Color rowHighlight(render::Renderer& renderer, Rect bounds, const Theme& theme, bool selected) {
  const auto& p = theme.palette;
  const auto inner = util::rectInset(bounds, Margins::uniform(1));
  const auto fill = selected ? (p.systemColors ? p.accent : p.surfaceActive) : p.surfaceHover;
  renderer.drawRectFilled(inner, fill, theme.metrics.cornerRadius * .75f);
  if (selected) {
    renderer.drawRectFilled({inner.x + 1, inner.y + 3, 3, inner.height - 6}, p.accent, 1.5f);
  }

  return fill;
}
} // namespace glacier::detail
