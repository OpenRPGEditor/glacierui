#pragma once

#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/input/ScrollBar.hpp"

namespace glacier {
// A two-axis viewport for widgets that draw their own content. Use origin()
// to place the content and view() to clip it before rendering the scrollbars.
class ScrollViewport {
public:
  void layout(Rect frame, float width, float height) {
    frame.width = util::max(0.f, frame.width);
    frame.height = util::max(0.f, frame.height);
    const float bar = util::min(14.f, util::min(frame.width, frame.height));
    const bool needX = width > frame.width || (height > frame.height && width > frame.width - bar);
    const bool needY = height > frame.height || (needX && height > frame.height - bar);
    m_view = {frame.x, frame.y, util::max(0.f, frame.width - (needY ? bar : 0.f)), util::max(0.f, frame.height - (needX ? bar : 0.f))};
    m_x.setGeometry({frame.x, m_view.bottom(), m_view.width, bar});
    m_y.setGeometry({m_view.right(), frame.y, bar, m_view.height});
    m_x.setRange(0, util::max(0.f, width - m_view.width));
    m_y.setRange(0, util::max(0.f, height - m_view.height));
    m_x.setPageStep(m_view.width);
    m_y.setPageStep(m_view.height);
    if (m_drag && m_drag->maximum() <= 0) {
      m_drag->setPressed(false);
      m_drag = nullptr;
    }
  }

  [[nodiscard]] Vec2 offset() const {
    return {m_x.value(), m_y.value()};
  }

  [[nodiscard]] bool dragging() const {
    return m_drag != nullptr;
  }

  void scrollTo(float x, float y) {
    m_x.setValue(x);
    m_y.setValue(y);
  }

  [[nodiscard]] Vec2 origin() const {
    return {m_view.x - m_x.value(), m_view.y - m_y.value()};
  }

  [[nodiscard]] Rect view() const {
    return m_view;
  }

  bool handle(const render::InputEvent& event, Vec2 pointer) {
    using enum render::InputEventType;
    if (event.type == MouseWheel && m_view.contains(pointer)) {
      scrollTo(m_x.value() - (event.shift ? event.y : event.x) * 48, m_y.value() - (event.shift ? 0 : event.y) * 48);
      return true;
    }

    if (m_drag && (event.type == FocusLost || event.type == MouseUp || event.type == KeyEscape || (event.type == MouseMove && event.leftButtonHeld == false))) {
      m_drag->setPressed(false);
      m_drag = nullptr;
      return true;
    }

    const Vec2 pos{event.x, event.y};
    if (event.type == MouseMove && m_drag) {
      m_drag->setValueFromPoint({pos.x + m_offset.x, pos.y + m_offset.y});
      return true;
    }

    for (auto* bar : {&m_x, &m_y}) {
      if (event.type == MouseLeave || event.type == FocusLost) {
        bar->setHovered(false);
      }

      if (bar->maximum() <= 0) {
        continue;
      }

      const bool inside = bar->geometry().contains(pos);
      if (event.type == MouseMove) {
        bar->setHovered(inside);
      }

      if (event.type == MouseDown && event.button == 1 && inside) {
        m_drag = bar;
        m_drag->setPressed(true);
        const auto thumb = bar->thumbRect();
        m_offset = {};
        if (thumb.contains(pos)) {
          m_offset = {thumb.x + thumb.width / 2 - pos.x, thumb.y + thumb.height / 2 - pos.y};
        } else {
          bar->setValueFromPoint(pos);
        }

        return true;
      }
    }

    return false;
  }

  void render(render::Renderer& renderer, const Theme& theme) {
    for (auto* bar : {&m_x, &m_y}) {
      if (bar->maximum() > 0) {
        bar->render(renderer, theme);
      }
    }
  }

private:
  ScrollBar m_x{Orientation::Horizontal};
  ScrollBar m_y;
  ScrollBar* m_drag{};
  Vec2 m_offset{};
  Rect m_view{};
};
} // namespace glacier
