#include "glacier/widgets/input/ScrollBar.hpp"
#include "glacier/core/Types.hpp"

namespace glacier {
Rect ScrollBar::thumbRect() const {
  const auto g = geometry();
  const float length = m_vertical ? g.height : g.width;
  const float size = util::min(length, util::max(18.f, length * m_page / (m_page + m_max - m_min)));
  const float offset = (length - size) * normalizedValue();
  if (m_vertical) {
    return {.x = g.x, .y = g.y + offset, .width = g.width, .height = size};
  }

  return visualRect({.x = g.x + offset, .y = g.y, .width = size, .height = g.height});
}

void ScrollBar::setValueFromPoint(Vec2 point) {
  const auto g = geometry();
  const auto thumb = thumbRect();
  const float pos = m_vertical ? point.y - g.y : visualPoint(point).x - g.x;
  const float size = m_vertical ? thumb.height : thumb.width;
  const float span = (m_vertical ? g.height : g.width) - size;
  if (span > 0) {
    setValue(util::lerp(m_min, m_max, (pos - size * .5f) / span));
  }
}

void ScrollBar::paint(render::Renderer& renderer, const Theme& theme) {
  const auto& p = theme.palette;
  const auto style = animatedStyle(renderer, theme, "ScrollBar",
                                   {!isEnabled()  ? p.textDisabled
                                    : isPressed() ? p.accentHover
                                    : isHovered() ? p.accent
                                                  : util::colorLerp(p.border, p.accent, .5f),
                                    p.base, p.border, 1, util::min(geometry().width, geometry().height) * .5f});
  renderer.drawRect(geometry(), style.background, style.border, style.radius, style.borderWidth);
  renderer.drawRectFilled(util::rectInset(thumbRect(), Margins::uniform(3)), style.foreground, style.radius);
}
} // namespace glacier
