#include "glacier/widgets/containers/ScrollArea.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/core/GripStyle.hpp"
#include "glacier/widgets/views/ViewScrollBar.hpp"

#include <cmath>

namespace glacier {
namespace {
constexpr float gkScrollStep = 28.F;
constexpr float gkGutter = 10.F;
constexpr float gkHitWidth = 14.F;
} // namespace

ScrollArea::ScrollArea(Widget* parent)
: Widget(parent) {
  const auto reset = [this](bool active) {
    if (!active) {
      clearInteraction();
      setFocused(false);
    }
  };

  visibilityChanged.connect(reset);
  enabledChanged.connect(reset);
}

void ScrollArea::clearInteraction() noexcept {
  m_scroll = {};
  m_pointer.reset();
  m_fade = {};
  m_expansion = 0;
  setHovered(false);
  setPressed(false);
}

void ScrollArea::setContentWidget(Widget* content) noexcept {
  if (content != m_content) {
    clearInteraction();
    m_content = content;
  }

  updateContentGeometry();
}

float ScrollArea::maxScrollY() const noexcept {
  if (!m_content) {
    return 0.F;
  }

  const float height = util::max(m_content->sizeHint().height, m_content->minimumSizeHint().height);
  return util::max(0.F, height - geometry().height);
}

Rect ScrollArea::trackRect(float maximum) const noexcept {
  const auto frame = geometry();
  if ((m_autoHide && maximum <= 0) || frame.height <= 8 || frame.width <= 4) {
    return {};
  }

  const float width = util::min(gkGutter, frame.width) - 4;
  return visualRect({.x = frame.right() - width - 2, .y = frame.y + 2, .width = width, .height = frame.height - 4});
}

Rect ScrollArea::thumbRect(Rect track, float maximum) const noexcept {
  if (track.height <= 0 || maximum <= 0) {
    return track;
  }

  const float height = geometry().height;
  const float length = detail::ViewScrollBar::thumbLength(track.height, height / (height + maximum));
  const float top = util::lerp(track.y, track.bottom() - length, util::saturate(m_scrollOffsetY / maximum));
  return {.x = track.x - m_expansion, .y = top, .width = track.width + (2 * m_expansion), .height = length};
}

Rect ScrollArea::scrollbarTrackRect() const noexcept {
  return trackRect(maxScrollY());
}

Rect ScrollArea::scrollbarThumbRect() const noexcept {
  const float maximum = maxScrollY();
  return thumbRect(trackRect(maximum), maximum);
}

bool ScrollArea::containsPointer(Vec2 point) const noexcept {
  if (!geometry().contains(point)) {
    return false;
  }

  for (auto* widget = parentWidget(); widget != nullptr; widget = widget->parentWidget()) {
    if (const auto* area = dynamic_cast<ScrollArea*>(widget); area != nullptr && !area->geometry().contains(point)) {
      return false;
    }
  }

  return true;
}

void ScrollArea::setScrollOffsetY(float offset) {
  if (std::isfinite(offset)) {
    m_scrollOffsetY = offset;
    updateContentGeometry();
  }
}

bool ScrollArea::handleScrollBarEvent(const render::InputEvent& event) {
  using enum render::InputEventType;
  if (!isVisible() || !isEnabled()) {
    clearInteraction();
    return false;
  }

  const auto key = event.type;
  if (key == FocusLost || (key == MouseDown && event.button == 1)) {
    setFocused(false);
  }

  const bool keyboard = key == KeyUp || key == KeyDown || key == KeyHome || key == KeyEnd || key == KeySpace;
  if (!keyboard && key != MouseMove && key != MouseDown && key != MouseUp && key != MouseLeave && key != FocusLost && key != KeyEscape) {
    return false;
  }

  const float maximum = updateContentGeometry();
  if (maximum <= 0) {
    return false;
  }

  if (keyboard) {
    if (!isFocused() || event.alt || event.control || (m_content != nullptr && FocusChain(*m_content).current() != nullptr)) {
      return false;
    }

    if (key == KeyHome || key == KeyEnd) {
      setScrollOffsetY(key == KeyHome ? 0.F : maximum);
    } else {
      const float distance = key == KeySpace ? geometry().height : gkScrollStep;
      const bool up = key == KeyUp || (key == KeySpace && event.shift);
      setScrollOffsetY(m_scrollOffsetY + (up ? -distance : distance));
    }

    return true;
  }

  if (key == FocusLost || key == MouseLeave) {
    m_pointer.reset();
  } else if (key == MouseDown || key == MouseMove || key == MouseUp) {
    m_pointer = Vec2{.x = event.x, .y = event.y};
  }

  const auto track = trackRect(maximum);
  const auto frame = geometry();
  const float width = util::min(gkHitWidth, frame.width);
  const auto target = visualRect({.x = frame.right() - width, .y = track.y, .width = width, .height = track.height});
  const bool inside = m_pointer && containsPointer(*m_pointer);
  if (!inside && !m_scroll.dragging() && (key == MouseMove || key == MouseDown || key == MouseUp)) {
    m_scroll = {};
    setHovered(false);
    return false;
  }

  const float initial = m_scrollOffsetY / maximum;
  float position = initial;
  const bool handled = m_scroll.handleThumb(target, thumbRect(track, maximum).height, isRightToLeft(), event, position);
  setPressed(m_scroll.dragging());
  setHovered(inside && m_scroll.hovered());
  if (handled && key == MouseDown && (m_content == nullptr || FocusChain(*m_content).current() == nullptr)) {
    setFocused(true);
  }

  if (position != initial) {
    setScrollOffsetY(position * maximum);
  }

  return handled;
}

bool ScrollArea::handleWheel(float deltaY) {
  return m_pointer && handleWheel(deltaY, *m_pointer);
}

bool ScrollArea::handleWheel(float deltaY, const Vec2& mousePos) {
  if (!isVisible() || !isEnabled() || !std::isfinite(deltaY) || deltaY == 0 || !containsPointer(mousePos)) {
    return false;
  }

  const float previous = m_scrollOffsetY;
  setScrollOffsetY(m_scrollOffsetY - (deltaY * gkScrollStep));
  return m_scrollOffsetY != previous;
}

float ScrollArea::updateContentGeometry() {
  const bool rtl = isRightToLeft();
  const bool directionChanged = m_contentRtl != rtl;
  if (directionChanged) {
    m_contentRtl = rtl;
    clearInteraction();
  }

  const float maximum = maxScrollY();
  if (maximum <= 0 && (m_scroll.dragging() || m_scroll.hovered())) {
    clearInteraction();
  }

  m_scrollOffsetY = util::clamp(m_scrollOffsetY, 0.F, maximum);
  if (m_content != nullptr) {
    const auto frame = geometry();
    const float reserve = (!m_autoHide || maximum > 0) ? gkGutter : 0.F;
    const auto content = visualRect({.x = frame.x, .y = frame.y - m_scrollOffsetY, .width = util::max(0.F, frame.width - reserve), .height = frame.height + maximum});
    // With no scrollbar gutter the frame stays put, but its children must swap sides.
    if (directionChanged || m_content->geometry() != content) {
      m_content->setGeometry(content);
    }
  }

  return maximum;
}

void ScrollArea::setGeometry(const Rect& rect) {
  Widget::setGeometry(rect);
  updateContentGeometry();
}

void ScrollArea::render(render::Renderer& renderer, const Theme& theme) {
  if (!isVisible()) {
    return;
  }

  if (!isEnabled() && (m_scroll.dragging() || m_scroll.hovered())) {
    clearInteraction();
  }

  const float maximum = updateContentGeometry();
  const auto frame = geometry();
  const auto& palette = theme.palette;
  const auto panel =
      styled(theme, styleType(),
             {.foreground = palette.textPrimary, .background = palette.windowBg, .border = palette.border, .borderWidth = theme.metrics.borderWidth, .radius = theme.metrics.cornerRadius});
  renderer.drawRect(frame, panel.background, panel.border, panel.radius, panel.borderWidth);
  renderer.pushClipRect(util::rectInset(frame, Margins::uniform(panel.borderWidth)));
  if (m_content != nullptr) {
    m_content->render(renderer, theme);
  }

  const auto track = trackRect(maximum);
  if (track.height > 0) {
    const bool active = isEnabled() && maximum > 0;
    const bool hover = active && m_scroll.hovered();
    const bool held = active && m_scroll.dragging();
    const auto grip = detail::GripStyle::sample(renderer, theme, m_fade, hover, held, palette.textDisabled);
    m_expansion = grip.hover + grip.held;
    const auto style =
        styled(theme, "ScrollBar", {.foreground = active ? grip.face : palette.textDisabled, .background = palette.surface, .border = palette.border, .borderWidth = 0.F, .radius = 3.F});
    renderer.drawRect(track, style.background, style.border, style.radius, style.borderWidth);
    renderer.drawRectFilled(thumbRect(track, maximum), style.foreground, style.radius);
  }

  renderer.popClipRect();
  if (isFocused() && isEnabled() && maximum > 0) {
    paintFocus(renderer, theme);
  }
}
} // namespace glacier
