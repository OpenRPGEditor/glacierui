#include "glacier/widgets/containers/ScrollArea.hpp"
#include "glacier/util/Utilities.hpp"

namespace glacier {

ScrollArea::ScrollArea(Widget* parent)
: Widget(parent) {}

void ScrollArea::setContentWidget(Widget* content) noexcept {
  m_content = content;
  updateContentGeometry();
}

float ScrollArea::maxScrollY() const noexcept {
  if (!m_content) {
    return 0.0f;
  }

  const float contentH = util::max(m_content->sizeHint().height, m_content->minimumSizeHint().height);
  return util::max(0.0f, contentH - geometry().height);
}

Rect ScrollArea::scrollbarTrackRect() const noexcept {
  const Rect& g = geometry();
  if ((m_autoHide && maxScrollY() <= 0.0f) || g.height <= 8.0f) {
    return {};
  }

  return {g.right() - 8.0f, g.y + 2.0f, 6.0f, util::max(0.0f, g.height - 4.0f)};
}

Rect ScrollArea::scrollbarThumbRect() const noexcept {
  const Rect track = scrollbarTrackRect();
  const float maxS = maxScrollY();
  if (track.height <= 0.0f || maxS <= 0.0f) {
    return track;
  }

  const Rect& g = geometry();
  const float contentH = g.height + maxS;
  const float thumbH = util::clamp(track.height * (g.height / contentH), 20.0f, track.height);
  const float t = util::invLerp(0.0f, maxS, m_scrollOffsetY);
  const float thumbY = util::lerp(track.y, track.bottom() - thumbH, t);
  return {track.x, thumbY, track.width, thumbH};
}

void ScrollArea::setScrollOffsetY(float offset) {
  m_scrollOffsetY = util::clamp(offset, 0.0f, maxScrollY());
  updateContentGeometry();
}

bool ScrollArea::handleWheel(float deltaY, const Vec2& mousePos) {
  if (!isVisible() || !isEnabled() || !util::rectContainsPoint(geometry(), mousePos)) {
    return false;
  }

  constexpr float kScrollStep = 28.0f;
  const float prev = m_scrollOffsetY;
  setScrollOffsetY(m_scrollOffsetY - deltaY * kScrollStep);
  return m_scrollOffsetY != prev || maxScrollY() > 0.0f;
}

void ScrollArea::updateContentGeometry() {
  if (!m_content) {
    return;
  }

  const Rect& g = geometry();
  const float maxS = maxScrollY();
  m_scrollOffsetY = util::clamp(m_scrollOffsetY, 0.0f, maxS);
  const float contentH = util::max(g.height, util::max(m_content->sizeHint().height, m_content->minimumSizeHint().height));
  const float scrollbarReserve = (!m_autoHide || maxS > 0.0f) ? 10.0f : 0.0f;
  m_content->setGeometry({g.x, g.y - m_scrollOffsetY, util::max(0.0f, g.width - scrollbarReserve), contentH});
}

void ScrollArea::setGeometry(const Rect& rect) {
  Widget::setGeometry(rect);
  updateContentGeometry();
}

void ScrollArea::render(render::Renderer& renderer, const Theme& theme) {
  if (!isVisible()) {
    return;
  }

  const Rect& g = geometry();
  renderer.drawRect(g, theme.palette.windowBg, theme.palette.border, theme.metrics.cornerRadius, theme.metrics.borderWidth);
  const Rect clip = util::rectInset(g, Margins::uniform(theme.metrics.borderWidth));
  renderer.pushClipRect(clip);
  if (m_content) {
    m_content->render(renderer, theme);
  }

  const Rect track = scrollbarTrackRect();
  if (track.height > 0.0f) {
    const Rect thumb = scrollbarThumbRect();
    renderer.drawRectFilled(track, theme.palette.surface, 3.0f);
    renderer.drawRectFilled(thumb, theme.palette.accent, 3.0f);
  }

  renderer.popClipRect();
}

} // namespace glacier
