#include "glacier/widgets/containers/Splitter.hpp"
#include "glacier/util/Utilities.hpp"

namespace glacier {

Splitter::Splitter(Orientation orientation, Widget* parent)
: Widget(parent)
, m_orientation(orientation) {}

void Splitter::setWidgets(Widget* first, Widget* second) noexcept {
  m_first = first;
  m_second = second;
  applySplitLayout();
}

void Splitter::setRatio(float ratio) noexcept {
  const float clamped = util::clamp(ratio, 0.1f, 0.9f);
  if (clamped != m_ratio) {
    m_ratio = clamped;
    applySplitLayout();
  }
}

Rect Splitter::handleRect() const noexcept {
  const Rect& rect = geometry();
  if (m_orientation == Orientation::Horizontal) {
    const float firstW = util::max(0.0f, (rect.width - kHandleSize) * m_ratio);
    return {rect.x + firstW, rect.y, kHandleSize, rect.height};
  }
  const float firstH = util::max(0.0f, (rect.height - kHandleSize) * m_ratio);
  return {rect.x, rect.y + firstH, rect.width, kHandleSize};
}

bool Splitter::handleMouseDown(const Vec2& p) {
  if (!isVisible() || !isEnabled()) {
    return false;
  }
  const Rect hit = util::rectExpand(handleRect(), 3.0f);
  if (util::rectContainsPoint(hit, p)) {
    m_dragging = true;
    setPressed(true);
    return true;
  }
  return false;
}

bool Splitter::handleMouseMove(const Vec2& p) {
  if (!isVisible() || !isEnabled()) {
    m_dragging = false;
    setPressed(false);
    setHovered(false);
    return false;
  }
  if (m_dragging) {
    const Rect& rect = geometry();
    if (m_orientation == Orientation::Horizontal) {
      const float usable = util::max(1.0f, rect.width - kHandleSize);
      setRatio(util::invLerp(rect.x, rect.x + usable, p.x - kHandleSize * 0.5f));
    } else {
      const float usable = util::max(1.0f, rect.height - kHandleSize);
      setRatio(util::invLerp(rect.y, rect.y + usable, p.y - kHandleSize * 0.5f));
    }
    return true;
  }
  const Rect hit = util::rectExpand(handleRect(), 3.0f);
  setHovered(util::rectContainsPoint(hit, p));
  return isHovered();
}

void Splitter::handleMouseUp() noexcept {
  m_dragging = false;
  setPressed(false);
}

void Splitter::applySplitLayout() {
  const Rect& rect = geometry();
  if (m_orientation == Orientation::Horizontal) {
    const float firstW = util::max(0.0f, (rect.width - kHandleSize) * m_ratio);
    const auto [firstRect, secondRect] = util::rectSplitHorizontal(rect, firstW, kHandleSize);
    if (m_first) {
      m_first->setGeometry(firstRect);
    }
    if (m_second) {
      m_second->setGeometry(secondRect);
    }
  } else {
    const float firstH = util::max(0.0f, (rect.height - kHandleSize) * m_ratio);
    const auto [firstRect, secondRect] = util::rectSplitVertical(rect, firstH, kHandleSize);
    if (m_first) {
      m_first->setGeometry(firstRect);
    }
    if (m_second) {
      m_second->setGeometry(secondRect);
    }
  }
}

void Splitter::setGeometry(const Rect& rect) {
  Widget::setGeometry(rect);
  applySplitLayout();
}

void Splitter::render(render::Renderer& renderer, const Theme& theme) {
  if (!isVisible()) {
    return;
  }
  if (m_first) {
    m_first->render(renderer, theme);
  }
  if (m_second) {
    m_second->render(renderer, theme);
  }
  const Rect hr = handleRect();
  const Color col = (m_dragging || isHovered()) ? theme.palette.accent : theme.palette.border;
  renderer.drawRectFilled(hr, col, 2.0f);
}

} // namespace glacier
