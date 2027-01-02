#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/windows/Window.hpp"

namespace glacier {
namespace {

constexpr float gkEdgeWidth = 5.F;
constexpr float gkGripSize = 14.F;

bool overGrip(Rect bounds, Vec2 point) {
  return Rect{.x = bounds.right() - gkGripSize, .y = bounds.bottom() - gkGripSize, .width = gkGripSize, .height = gkGripSize}.contains(point);
}

} // namespace

void Dialog::setResizable(bool enabled) noexcept {
  if (enabled != m_resizable) {
    m_resizable = enabled;
    m_hotGrip = false;
    m_dragging = false;
  }
}

void Dialog::render(render::Renderer& renderer, const Theme& theme) {
  Window::render(renderer, theme);
  if (!m_resizable || !isOpen() || !isVisible()) {
    return;
  }

  const auto bounds = geometry();
  const bool active = m_dragging && m_horizontal == Edge::End && m_vertical == Edge::End;
  const Color idle = m_hotGrip ? theme.palette.textPrimary : theme.palette.border;
  const Color ink = active ? theme.palette.accent : idle;
  for (const float offset : {8.F, 12.F}) {
    renderer.drawLine({.x = bounds.right() - offset, .y = bounds.bottom() - 4.F}, {.x = bounds.right() - 4.F, .y = bounds.bottom() - offset}, ink, active ? 2.F : 1.5F);
  }
}

void Dialog::layoutIn(Rect area, Size desired) {
  const auto bounds = geometry();
  if (m_resizable) {
    if (m_requested.width > 0) {
      desired.width = m_requested.width;
    }

    if (m_requested.height > 0) {
      desired.height = m_requested.height;
    }

    desired = desired.expandedTo(minimumSize()).boundedTo(maximumSize());
  }

  const auto size = desired.boundedTo(area.size());
  const float left = m_positioned ? bounds.x : area.x + ((area.width - size.width) / 2);
  const float top = m_positioned ? bounds.y : area.y + ((area.height - size.height) / 2);
  setGeometry({.x = util::clamp(left, area.x, area.right() - size.width), .y = util::clamp(top, area.y, area.bottom() - size.height), .width = size.width, .height = size.height});
}

bool Dialog::beginDrag(Vec2 point) {
  const auto bounds = geometry();
  if (!bounds.contains(point)) {
    return false;
  }

  const auto edge = [width = overGrip(bounds, point) ? gkGripSize : gkEdgeWidth](float value, float start, float end) {
    if (value <= start + width) {
      return Edge::Start;
    }

    return value >= end - width ? Edge::End : Edge::None;
  };

  m_horizontal = m_resizable ? edge(point.x, bounds.x, bounds.right()) : Edge::None;
  m_vertical = m_resizable ? edge(point.y, bounds.y, bounds.bottom()) : Edge::None;
  if (m_horizontal == Edge::None && m_vertical == Edge::None && (!m_movable || point.y > bounds.y + skTitleBarHeight)) {
    return false;
  }

  m_offset = point - Vec2{.x = m_horizontal == Edge::End ? bounds.right() : bounds.x, .y = m_vertical == Edge::End ? bounds.bottom() : bounds.y};
  m_dragging = true;
  return true;
}

void Dialog::resizeTo(Vec2 point, Rect area) {
  auto bounds = geometry();
  const auto minimum = minimumSize().expandedTo({.width = skTitleBarHeight, .height = skTitleBarHeight});
  const auto maximum = maximumSize();
  const auto resize = [](Edge edge, float target, float start, float end, float low, float high, float& origin, float& extent) {
    const float fixed = edge == Edge::Start ? origin + extent : origin;
    const float limit = util::min(high, edge == Edge::Start ? fixed - start : end - fixed);
    extent = util::clamp(edge == Edge::Start ? fixed - target : target - fixed, util::min(low, limit), limit);
    if (edge == Edge::Start) {
      origin = fixed - extent;
    }
  };

  if (m_horizontal != Edge::None) {
    resize(m_horizontal, point.x, area.x, area.right(), minimum.width, maximum.width, bounds.x, bounds.width);
    m_requested.width = bounds.width;
  }

  if (m_vertical != Edge::None) {
    resize(m_vertical, point.y, area.y, area.bottom(), minimum.height, maximum.height, bounds.y, bounds.height);
    m_requested.height = bounds.height;
  }

  setGeometry(bounds);
}

bool Dialog::handleMove(const render::InputEvent& event, Rect area) {
  using enum render::InputEventType;
  const Vec2 point{.x = event.x, .y = event.y};
  if (event.type == MouseMove || event.type == MouseLeave || event.type == FocusLost) {
    m_hotGrip = m_resizable && event.type == MouseMove && overGrip(geometry(), point);
  }

  if (!m_dragging && handleTitleBar(event)) {
    return true;
  }

  if (!isOpen() || !isVisible() || !isEnabled()) {
    m_dragging = false;
    return false;
  }

  if (!m_dragging) {
    return event.type == MouseDown && event.button == 1 && beginDrag(point);
  }

  if (event.type == FocusLost || event.type == KeyEscape || (event.type == MouseMove && event.leftButtonHeld == false)) {
    m_dragging = false;
    return true;
  }

  if (event.type == MouseMove || (event.type == MouseUp && event.button == 1)) {
    m_positioned = true;
    m_dragging = event.type != MouseUp;
    const auto target = point - m_offset;
    if (m_horizontal != Edge::None || m_vertical != Edge::None) {
      resizeTo(target, area);
    } else {
      const auto size = geometry().size();
      setGeometry({.x = target.x, .y = target.y, .width = size.width, .height = size.height});
      layoutIn(area, size);
    }

    return true;
  }

  return false;
}

} // namespace glacier
