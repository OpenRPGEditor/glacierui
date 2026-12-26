#pragma once
#include "glacier/util/Math.hpp"
#include <optional>

#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/core/Widget.hpp"

namespace glacier::detail {
// The hit area stays wide even when the idle thumb is narrow.
class ViewScrollBar {
public:
  struct Track {
    Rect bounds;
    int maximum;
    float length;
    float top;
    bool rtl{};
  };

  static Track track(Rect area, float header, int count, int page, bool rtl = false) {
    const float height = area.height - header;
    if (count <= page || height <= 1 || area.width <= 0) {
      return {};
    }

    const float width = util::min(14.F, area.width);
    const float length = util::min(height * .85f, util::max(20.f, height * page / count));
    return {
        .bounds = {.x = rtl ? area.x : area.right() - width, .y = area.y + header, .width = width, .height = height},
        .maximum = count - page,
        .length = length,
        .top = area.y + header,
        .rtl = rtl,
    };
  }

  bool handle(Track t, const render::InputEvent& event, int& first) {
    using enum render::InputEventType;
    if (!t.maximum || event.type == FocusLost) {
      *this = {};
      return false;
    }

    if (event.type == MouseLeave) {
      m_hovered = false;
    }

    if (event.type != MouseMove && event.type != MouseDown && event.type != MouseUp) {
      return false;
    }

    m_hovered = t.bounds.contains({event.x, event.y});
    const float travel = t.bounds.height - t.length;
    if (event.type == MouseDown) {
      if (!m_hovered || event.button != 1) {
        return false;
      }

      const float offset = event.y - t.top - travel * first / t.maximum;
      if (offset < 0 || offset >= t.length) {
        m_grab = t.length * .5f;
      } else {
        m_grab = offset;
      }
    }

    if (event.type == MouseUp && (event.button != 1 || !m_grab)) {
      return false;
    }

    if (event.type == MouseMove && event.leftButtonHeld == false) {
      m_grab.reset();
    }

    if (m_grab) {
      const float ratio = util::clamp((event.y - t.top - *m_grab) / travel, 0.f, 1.f);
      first = int(ratio * t.maximum + .5f);
      if (event.type == MouseUp) {
        m_grab.reset();
      }

      return true;
    }

    return m_hovered;
  }

  void paint(render::Renderer& renderer, const Theme& theme, Track t, int first) const {
    if (!t.maximum) {
      return;
    }

    const bool active = m_hovered || m_grab;
    const float width = util::min(active ? 10.f : 3.f, t.bounds.width);
    const float inset = util::min(2.F, t.bounds.width - width);
    const float position = t.rtl ? t.bounds.x + inset : t.bounds.right() - width - inset;
    const float y = t.top + (t.bounds.height - t.length) * first / t.maximum;
    if (active) {
      renderer.drawRectFilled(t.bounds, theme.palette.base, 4);
    }

    const auto idle = m_hovered ? theme.palette.accent : theme.palette.textDisabled;
    renderer.drawRectFilled({.x = position, .y = y, .width = width, .height = t.length}, m_grab ? theme.palette.accentHover : idle, width * .5F);
  }

private:
  bool m_hovered{};
  std::optional<float> m_grab;
};
} // namespace glacier::detail
