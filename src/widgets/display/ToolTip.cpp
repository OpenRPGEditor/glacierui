#include "glacier/widgets/display/ToolTip.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/bars/ToolBar.hpp"

namespace glacier {
void ToolTip::cancel() noexcept {
  m_pointer.reset();
  m_target = 0;
  m_candidate = 0;
  m_bounds = {};
}

void ToolTip::handleEvent(const render::InputEvent& event) {
  using enum render::InputEventType;
  if (event.type == MouseDown) {
    m_dragging = true;
  }

  if (event.type == MouseUp || event.type == FocusLost || event.type == MouseLeave) {
    m_dragging = false;
  }

  if (event.type == MouseMove && event.leftButtonHeld) {
    m_dragging = *event.leftButtonHeld;
  }

  if (event.type != MouseMove || m_dragging) {
    cancel();
    return;
  }

  m_pointer = Vec2{event.x, event.y};
}

void ToolTip::track(const Widget& root) {
  if (!m_pointer || !root.isVisible() || !root.geometry().contains(*m_pointer)) {
    return;
  }

  auto* hit = &root;
  m_candidate = 0;
  while (hit) {
    if (!hit->toolTip().empty()) {
      m_candidate = hit->objectId();
      m_hint = hit->toolTip();
    }

    if (const auto* toolbar = dynamic_cast<const ToolBar*>(hit)) {
      if (const auto* action = toolbar->actionAt(*m_pointer); action && !action->toolTip().empty()) {
        m_candidate = action->objectId();
        m_hint = action->toolTip();
      }
    }

    const auto& children = hit->children();
    hit = nullptr;
    for (auto it = children.rbegin(); it != children.rend(); ++it) {
      const auto* child = dynamic_cast<const Widget*>(it->get());
      if (child && child->isVisible() && child->geometry().contains(*m_pointer)) {
        hit = child;
        break;
      }
    }
  }
}

void ToolTip::render(render::Renderer& renderer, const Theme& theme, Rect viewport, FrameClock::time_point now) {
  m_bounds = {};
  const auto target = std::exchange(m_candidate, 0);
  if (!m_pointer || !target || !viewport.contains(*m_pointer)) {
    m_target = 0;
    return;
  }

  if (target != m_target || m_hint != m_text) {
    m_target = target;
    m_text = m_hint;
    m_start = now;
  }

  if (now - m_start < m_delay || viewport.width <= 20 || viewport.height <= 14) {
    return;
  }

  constexpr float padX = 10;
  constexpr float padY = 7;
  const auto maxWidth = util::min(480.f, viewport.width - 2 * padX);
  const float lineHeight = renderer.measureText("Ag").height + 2;
  std::vector<std::string_view> lines;
  float width = 0;
  std::string_view remaining = m_text;
  for (;;) {
    const auto newline = remaining.find('\n');
    auto line = remaining.substr(0, newline);
    if (line.ends_with('\r')) {
      line.remove_suffix(1);
    }

    // Wrap at word boundaries and leave shaping of each UTF-8 run to the renderer.
    do {
      auto end = line.size();
      for (auto space = line.find(' '); space != line.npos; space = line.find(' ', space + 1)) {
        const auto next = line.find(' ', space + 1);
        if (space && renderer.measureText(line.substr(0, next)).width > maxWidth) {
          end = space;
          break;
        }
      }

      const auto part = line.substr(0, end);
      lines.push_back(part);
      width = util::max(width, renderer.measureText(part).width);
      line.remove_prefix(end == line.size() ? end : end + 1);
    } while (!line.empty());
    if (newline == remaining.npos) {
      break;
    }

    remaining.remove_prefix(newline + 1);
  }

  width = util::min(width, maxWidth) + 2 * padX;
  const float height = util::min(viewport.height, lineHeight * lines.size() + 2 * padY);
  const float x = util::clamp(m_pointer->x + 10, viewport.x, viewport.right() - width);
  float y = m_pointer->y + 20;
  if (y + height > viewport.bottom()) {
    y = m_pointer->y - height - 8;
  }

  m_bounds = {x, util::clamp(y, viewport.y, viewport.bottom() - height), width, height};

  renderer.pushClipRect(viewport);
  renderer.drawDropShadow(m_bounds, theme.metrics.cornerRadius);
  renderer.drawRect(m_bounds, theme.palette.surface, theme.palette.border, theme.metrics.cornerRadius, theme.metrics.borderWidth);
  renderer.pushClipRect(m_bounds.inset({padX, padY, padX, padY}));
  float top = m_bounds.y + padY;
  for (auto line : lines) {
    renderer.drawText({x + padX, top}, line, theme.palette.textPrimary);
    top += lineHeight;
  }

  renderer.popClipRect();
  renderer.popClipRect();
}
} // namespace glacier
