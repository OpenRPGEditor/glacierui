#pragma once

#include "glacier/render/Renderer.hpp"
#include "glacier/util/Utilities.hpp"

#include <array>
#include <cmath>

namespace glacier::detail {

enum class Arrow {
  Up,
  Down,
  Right,
  Left
};

inline void drawArrow(render::Renderer& renderer, const Rect& rect, Arrow direction, const Color& color) {
  const float pixel = renderer.pixelSize();
  const auto snap = [pixel](float value) {
    return std::round(value / pixel) * pixel;
  };

  const Vec2 center = util::rectCenter(rect);
  const float half = util::min(4.f, util::min(rect.width, rect.height) * .3f);
  const bool horizontal = direction == Arrow::Right || direction == Arrow::Left;
  // Snap the axis of symmetry and keep the end caps off pixel centers.
  const float axis = snap(horizontal ? center.y : center.x);
  const float middle = snap(horizontal ? center.x : center.y) + pixel * .25f;
  const float depth = direction == Arrow::Up || direction == Arrow::Left ? -half * .5f : half * .5f;
  const auto point = [horizontal](float u, float v) {
    return horizontal ? Vec2{v, u} : Vec2{u, v};
  };

  const std::array path{point(axis - half, middle - depth), point(axis, middle + depth), point(axis + half, middle - depth)};
  renderer.drawStroke(path, color, 1.6f);
}

inline Rect spinButtonRect(const Rect& bounds, float width, Arrow direction) {
  if (bounds.width < width * 2.0f || bounds.height < 12.0f) {
    return {};
  }

  const float height = bounds.height * 0.5f;
  return {bounds.right() - width, bounds.y + (direction == Arrow::Up ? 0.0f : height), width, height};
}

inline void drawSpinButtons(render::Renderer& renderer, const Theme& theme, const Rect& up, const Rect& down, int hovered, const Color& text) {
  if (up.width <= 0.0f) {
    return;
  }

  const auto drawButton = [&](const Rect& rect, Arrow direction, bool hot) {
    renderer.drawRectFilled(util::rectInset(rect, Margins::uniform(2.0f)), hot ? theme.palette.surfaceHover : theme.palette.surface, theme.metrics.cornerRadius * 0.5f);
    drawArrow(renderer, rect, direction, hot ? theme.palette.accent : text);
  };

  drawButton(up, Arrow::Up, hovered == 1);
  drawButton(down, Arrow::Down, hovered == -1);
  renderer.drawLine({up.x, up.y + 4.0f}, {down.x, down.bottom() - 4.0f}, theme.palette.border, 1.0f);
  renderer.drawLine({down.x, down.y}, {down.right() - 4.0f, down.y}, theme.palette.border, 1.0f);
}

} // namespace glacier::detail
