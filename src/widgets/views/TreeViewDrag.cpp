#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/views/TreeView.hpp"

#include <cmath>

namespace glacier {
bool TreeView::handleDrag(const render::InputEvent& event) {
  using enum render::InputEventType;
  if (!isVisible() || !isEnabled() || event.type == FocusLost || event.type == KeyEscape || event.type == MouseDown) {
    cancelDrag();
    return event.type == KeyEscape;
  }

  if (event.type == MouseLeave) {
    m_drag.target.reset();
    m_pointer = {-1, -1};
    clearHover();
    return true;
  }

  if (event.type == MouseWheel) {
    handleWheel(event.y, m_pointer);
    updateDropTarget();
    return true;
  }

  if (event.type == MouseMove || (event.type == MouseUp && event.button == 1)) {
    m_pointer = {event.x, event.y};
    handleMouseMove(m_pointer);
    if (event.type == MouseMove && !event.leftButtonHeld.value_or(true)) {
      cancelDrag();
      return true;
    }

    const auto start = m_drag.start;
    if (std::hypot(event.x - start.x, event.y - start.y) >= 5.f) {
      m_drag.active = true;
    }

    if (isDragging()) {
      updateDropTarget();
    }

    if (event.type == MouseUp) {
      const auto drag = m_drag;
      cancelDrag();
      if (drag.target) {
        moveRequested.emit(*drag.target);
      } else if (!drag.active && rowAt(m_pointer) == drag.source) {
        setSelectedRow(drag.source);
      }
    }

    return true;
  }

  return event.type != Quit && event.type != Resize && event.type != DpiChanged && event.type != WindowMoved;
}

void TreeView::updateDropTarget() {
  m_drag.target.reset();
  const Rect bounds = geometry();
  if (!isDragging() || !bounds.contains(m_pointer) || m_pointer.y < bounds.y + headerHeight()) {
    return;
  }

  const auto now = Clock::now();
  const int direction = m_pointer.y < bounds.y + headerHeight() + 8 ? -1 : m_pointer.y >= bounds.bottom() - 8 ? 1 : 0;
  if (direction && now >= m_drag.nextScroll) {
    m_firstRow = util::clamp(firstVisibleRow() + direction, 0, util::max(0, rowCount() - visibleRowCount()));
    m_drag.nextScroll = now + std::chrono::milliseconds(85);
  }

  const int target = rowAt(m_pointer);
  if (target < 0 || target == m_drag.source || m_drag.source >= rowCount()) {
    return;
  }

  const float y = m_pointer.y - rowRect(target).y;
  const auto position = y < skRowHeight * .25f ? DropPosition::Before : y >= skRowHeight * .75f ? DropPosition::After : DropPosition::Into;
  const Drop request{m_drag.source, target, position};
  if (!m_validate || m_validate(request)) {
    m_drag.target = request;
  }
}

void TreeView::paintDrag(render::Renderer& renderer, const Theme& theme) const {
  if (!geometry().contains(m_pointer)) {
    return;
  }

  auto fill = theme.palette.accent;
  fill.a *= .22f;
  if (m_drag.target) {
    const auto& drop = *m_drag.target;
    const Rect target = rowRect(drop.target);
    if (drop.position == DropPosition::Into) {
      renderer.drawRect(target, fill, theme.palette.accent, 4.f, 1.5f);
    } else {
      const float y = drop.position == DropPosition::Before ? target.y : target.bottom();
      renderer.drawRectFilled({target.x + 4.f, y - 1.f, target.width - 8.f, 2.f}, theme.palette.accent);
    }
  }

  const auto label = rowLabel(m_drag.source);
  const auto size = renderer.measureText(label);
  const auto area = geometry();
  const float width = util::min(size.width + 18, area.width - 8);
  if (width <= 0 || area.height < skRowHeight + 8) {
    return;
  }

  const float x = util::clamp(m_pointer.x + 10, area.x + 4, area.right() - width - 4);
  const float y = m_pointer.y + skRowHeight + 16 < area.bottom() ? m_pointer.y + 12 : m_pointer.y - skRowHeight - 12;
  const Rect ghost{x, y, width, skRowHeight};
  auto background = theme.palette.surface;
  background.a *= .9f;
  renderer.drawRect(ghost, background, m_drag.target ? theme.palette.accent : theme.palette.border, 4, 1);
  renderer.pushClipRect(ghost);
  renderer.drawText({x + 9, util::centerTextInRect(ghost, size).y}, label, theme.palette.textPrimary);
  renderer.popClipRect();
}
} // namespace glacier
