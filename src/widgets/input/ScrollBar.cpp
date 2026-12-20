#include "glacier/widgets/input/ScrollBar.hpp"

namespace glacier {
Rect ScrollBar::thumbRect() const {
  const auto g = geometry();
  const float length = m_vertical ? g.height : g.width;
  const float size = util::min(length, util::max(18.f, length * m_page / (m_page + m_max - m_min)));
  const float offset = (length - size) * normalizedValue();
  return m_vertical ? Rect{g.x, g.y + offset, g.width, size} : Rect{g.x + offset, g.y, size, g.height};
}

void ScrollBar::setValueFromPoint(Vec2 point) {
  const auto g = geometry();
  const auto thumb = thumbRect();
  const float pos = m_vertical ? point.y - g.y : point.x - g.x;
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
                                    : isPressed() ? p.accent
                                    : isHovered() ? util::colorLerp(p.textSecondary, p.accent, .5f)
                                                  : util::colorLerp(p.border, p.textPrimary, .35f),
                                    p.base, p.border, 1, util::min(geometry().width, geometry().height) * .5f});
  renderer.drawRect(geometry(), style.background, style.border, style.radius, style.borderWidth);
  const auto thumb = util::rectInset(thumbRect(), Margins::uniform(2));
  renderer.drawRectFilled(thumb, style.foreground, style.radius);
  renderer.drawRectBorderGradient(thumb, util::colorLerp(style.foreground, p.textPrimary, .38f), style.background, renderer.pixelSize(), style.radius);
  if (isEnabled() && isPressed())
    renderer.drawRectFilled(thumb.inset(Margins::uniform(3)), p.accentText, style.radius);
}
} // namespace glacier
