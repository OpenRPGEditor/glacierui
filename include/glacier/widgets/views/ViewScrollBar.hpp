#pragma once
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Math.hpp"
#include <cmath>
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

  static float thumbLength(float height, float fraction) {
    return util::min(height * .85F, util::max(20.F, height * fraction));
  }

  static Track track(Rect area, float header, int count, int page, bool rtl = false) {
    const float height = area.height - header;
    if (count <= page || height <= 1 || area.width <= 0) {
      return {};
    }

    const float width = util::min(14.F, area.width);
    const float length = thumbLength(height, static_cast<float>(page) / static_cast<float>(count));
    return {
        .bounds = {.x = rtl ? area.x : area.right() - width, .y = area.y + header, .width = width, .height = height},
        .maximum = count - page,
        .length = length,
        .top = area.y + header,
        .rtl = rtl,
    };
  }

  [[nodiscard]] bool hovered() const noexcept {
    return m_hovered;
  }

  [[nodiscard]] bool dragging() const noexcept {
    return m_grab.has_value();
  }

  bool handle(Track track, const render::InputEvent& event, int& first) {
    const float initial = track.maximum > 0 ? static_cast<float>(first) / static_cast<float>(track.maximum) : 0.F;
    float position = initial;
    if (!handleThumb(track.bounds, track.length, track.rtl, event, position)) {
      return false;
    }

    if (position != initial) {
      first = static_cast<int>(std::lround(static_cast<double>(position) * track.maximum));
    }

    return true;
  }

  // Share pointer capture between row-based views and continuously scrolled
  // content. The normalized position is independent of device scale.
  bool handleThumb(Rect bounds, float length, bool rtl, const render::InputEvent& event, float& position) {
    using enum render::InputEventType;
    if (m_rtl != rtl) {
      m_hovered = false;
      m_grab.reset();
      m_rtl = rtl;
    }

    const float travel = bounds.height - length;
    if (travel <= 0 || bounds.width <= 0 || length <= 0 || event.type == FocusLost || event.type == KeyEscape) {
      const bool cancelled = dragging() && event.type == KeyEscape;
      *this = {};
      return cancelled;
    }

    if (event.type == MouseLeave) {
      m_hovered = false;
    }

    if (event.type != MouseMove && event.type != MouseDown && event.type != MouseUp) {
      return false;
    }

    m_hovered = bounds.contains({.x = event.x, .y = event.y});
    if (event.type == MouseDown) {
      if (!m_hovered || event.button != 1) {
        return false;
      }

      const float offset = event.y - (bounds.y + (travel * position));
      if (offset >= 0 && offset <= length) {
        m_grab = offset;
        return true;
      }

      m_grab = length * .5F;
    }

    if (event.type == MouseUp && (event.button != 1 || !m_grab)) {
      return false;
    }

    if (event.type == MouseMove && event.leftButtonHeld == false) {
      m_grab.reset();
    }

    if (m_grab) {
      position = util::clamp((event.y - bounds.y - *m_grab) / travel, 0.F, 1.F);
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
    const float width = util::min(active ? 10.F : 3.F, t.bounds.width);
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
  bool m_rtl{};
  bool m_hovered{};
  std::optional<float> m_grab;
};
} // namespace glacier::detail
