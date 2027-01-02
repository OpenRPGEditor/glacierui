#include "glacier/widgets/containers/Splitter.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/core/GripStyle.hpp"

#include <array>

namespace glacier {

Splitter::Splitter(Orientation orientation, Widget* parent)
: Widget(parent)
, m_orientation(orientation) {}

void Splitter::setWidgets(Widget* first, Widget* second) noexcept {
  const auto collapsed = m_collapsed;
  restore();
  m_first = first;
  m_second = second;
  if (collapsed) {
    setCollapsed(*collapsed);
    return;
  }

  applySplitLayout();
}

void Splitter::setRatio(float ratio) noexcept {
  const float clamped = util::clamp(ratio, 0.1f, 0.9f);
  if (clamped != m_ratio) {
    m_ratio = clamped;
    applySplitLayout();
  }
}

void Splitter::restore() noexcept {
  if (m_collapsed) {
    setCollapsed(*m_collapsed, false);
  }
}

void Splitter::setCollapsed(Side side, bool collapsed) noexcept {
  if (isCollapsed(side) == collapsed) {
    return;
  }

  handleMouseUp();
  setHovered(false);
  m_hotGrip.reset();
  if (m_collapsed) {
    if (Widget* previous = pane(*m_collapsed)) {
      previous->setVisible(m_wasVisible);
    }

    m_collapsed.reset();
  }

  if (collapsed) {
    m_collapsed = side;
    if (Widget* child = pane(side)) {
      m_wasVisible = child->isVisible();
      child->setVisible(false);
    }
  }

  applySplitLayout();
}

Rect Splitter::handleRect() const noexcept {
  const Rect& rect = geometry();
  const bool horizontal = m_orientation == Orientation::Horizontal;
  const float extent = horizontal ? rect.width : rect.height;
  const float thickness = util::min(skHandleSize, extent);
  const float ratio = m_collapsed ? (isCollapsed(Side::First) ? 0.f : 1.f) : m_ratio;
  const float offset = (extent - thickness) * ratio;
  return horizontal ? Rect{rect.x + offset, rect.y, thickness, rect.height} : Rect{rect.x, rect.y + offset, rect.width, thickness};
}

Rect Splitter::gripRect(Side side) const noexcept {
  if (m_collapsed && !isCollapsed(side)) {
    return {};
  }

  const Rect bar = handleRect();
  const bool horizontal = m_orientation == Orientation::Horizontal;
  const float length = horizontal ? bar.height : bar.width;
  const float size = util::min(24.f, length / 3.f);
  const float offset = (length - size) * .5f + (m_collapsed ? 0.f : (side == Side::First ? -size : size));
  return horizontal ? Rect{bar.x, bar.y + offset, bar.width, size} : Rect{bar.x + offset, bar.y, size, bar.height};
}

std::optional<Splitter::Side> Splitter::gripAt(const Vec2& point) const noexcept {
  for (Side side : {Side::First, Side::Second}) {
    const Rect grip = gripRect(side);
    if (grip.width > 0.f && grip.height > 0.f && util::rectContainsPoint(grip, point)) {
      return side;
    }
  }

  return {};
}

bool Splitter::handleMouseDown(const Vec2& p) {
  if (!handleMouseMove(p)) {
    return false;
  }

  if (m_hotGrip) {
    toggle(*m_hotGrip);
    return true;
  }

  const Rect bar = handleRect();
  m_dragOffset = m_orientation == Orientation::Horizontal ? p.x - bar.x : p.y - bar.y;
  m_dragging = true;
  setPressed(true);
  return true;
}

bool Splitter::handleMouseMove(const Vec2& p) {
  if (!isVisible() || !isEnabled()) {
    handleMouseUp();
    setHovered(false);
    m_hotGrip.reset();
    return false;
  }

  const Rect bar = handleRect();
  if (!m_dragging) {
    m_hotGrip = gripAt(p);
    setHovered(bar.width > 0.f && bar.height > 0.f && util::rectContainsPoint(util::rectExpand(bar, 3.f), p));
    return isHovered();
  }

  const Rect& rect = geometry();
  const bool horizontal = m_orientation == Orientation::Horizontal;
  const float usable = horizontal ? rect.width - bar.width : rect.height - bar.height;
  const float offset = (horizontal ? p.x - rect.x : p.y - rect.y) - m_dragOffset;
  if (usable > 0.f) {
    if (m_collapsed) {
      if ((isCollapsed(Side::First) ? offset : usable - offset) < 3.f) {
        return true;
      }

      restore();
      m_dragging = true;
      setPressed(true);
    }

    setRatio(offset / usable);
  }

  return true;
}

void Splitter::handleMouseUp() noexcept {
  m_dragging = false;
  setPressed(false);
}

void Splitter::applySplitLayout() {
  const Rect bar = handleRect();
  const Rect& rect = geometry();
  const auto [first, second] = m_orientation == Orientation::Horizontal ? util::rectSplitHorizontal(rect, bar.x - rect.x, bar.width) : util::rectSplitVertical(rect, bar.y - rect.y, bar.height);
  if (m_first) {
    m_first->setGeometry(first);
  }

  if (m_second) {
    m_second->setGeometry(second);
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

  if (m_first && !isCollapsed(Side::First)) {
    m_first->render(renderer, theme);
  }

  if (m_second && !isCollapsed(Side::Second)) {
    m_second->render(renderer, theme);
  }

  const bool horizontal = m_orientation == Orientation::Horizontal;
  if (m_dragging || isHovered()) {
    renderer.requestCursor(m_hotGrip ? Cursor::Shape::Pointer : horizontal ? Cursor::Shape::ResizeHorizontal : Cursor::Shape::ResizeVertical);
  }

  const Rect bar = handleRect();
  const auto handle = detail::GripStyle::sample(renderer, theme, m_gripFade, isHovered() && !m_hotGrip, m_dragging, theme.palette.border);
  handle.paint(renderer, bar, horizontal);
  if (!m_collapsed && (horizontal ? bar.height : bar.width) >= 48.f && util::min(bar.width, bar.height) >= 3.f) {
    const Vec2 center = util::rectCenter(bar);
    const Color ink = handle.mark;
    for (float offset : {-5.f, 0.f, 5.f}) {
      const float x = center.x + (horizontal ? 0.f : offset);
      const float y = center.y + (horizontal ? offset : 0.f);
      renderer.drawRectFilled({x - 1.25f, y - 1.25f, 2.5f, 2.5f}, ink, 1.25f);
    }
  }

  for (Side side : {Side::First, Side::Second}) {
    const Rect grip = gripRect(side);
    const float radius = util::min(grip.width, grip.height) * .32f;
    if (radius < 1.f) {
      continue;
    }

    const Vec2 center = util::rectCenter(grip);
    const float depth = (side == Side::First) != isCollapsed(side) ? -radius * .55f : radius * .55f;
    const auto point = [&](float u, float v) {
      return horizontal ? Vec2{center.x + u, center.y + v} : Vec2{center.x + v, center.y + u};
    };

    const std::array arrow{point(-depth, -radius), point(depth, 0.f), point(-depth, radius)};
    renderer.drawStroke(arrow, m_hotGrip == side ? theme.palette.accent : theme.palette.textPrimary, 1.6f);
  }
}

} // namespace glacier
