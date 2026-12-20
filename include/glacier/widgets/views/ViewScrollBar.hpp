#pragma once
#include "glacier/widgets/core/GripStyle.hpp"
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
  };
  static Track track(Rect g, float header, int count, int page) {
    const float height = g.height - header;
    if (count <= page || height <= 1 || g.width <= 0)
      return {};
    const float width = util::min(14.f, g.width);
    const float length = util::min(height * .85f, util::max(20.f, height * page / count));
    return {{g.right() - width, g.y + header, width, height}, count - page, length, g.y + header};
  }
  bool handle(Track t, const render::InputEvent& event, int& first) {
    using enum render::InputEventType;
    if (!t.maximum || event.type == FocusLost) {
      *this = {};
      return false;
    }
    if (event.type == MouseLeave)
      m_hovered = false;
    if (event.type != MouseMove && event.type != MouseDown && event.type != MouseUp)
      return false;
    m_hovered = t.bounds.contains({event.x, event.y});
    const float travel = t.bounds.height - t.length;
    if (event.type == MouseDown) {
      if (!m_hovered || event.button != 1)
        return false;
      const float offset = event.y - t.top - travel * first / t.maximum;
      if (offset < 0 || offset >= t.length)
        m_grab = t.length * .5f;
      else
        m_grab = offset;
    }
    if (event.type == MouseUp && (event.button != 1 || !m_grab))
      return false;
    if (event.type == MouseMove && event.leftButtonHeld == false)
      m_grab.reset();
    if (m_grab) {
      const float ratio = util::clamp((event.y - t.top - *m_grab) / travel, 0.f, 1.f);
      first = int(ratio * t.maximum + .5f);
      if (event.type == MouseUp)
        m_grab.reset();
      return true;
    }
    return m_hovered;
  }
  void paint(render::Renderer& renderer, const Theme& theme, Track t, int first) {
    if (!t.maximum)
      return;
    const auto grip = GripStyle::sample(renderer, theme, m_fade, m_hovered, m_grab.has_value(), theme.palette.border);
    const float width = util::min(5.f + grip.hover * 4.f + grip.held * 2.f, t.bounds.width);
    const float x = t.bounds.right() - width - 2;
    const float y = t.top + (t.bounds.height - t.length) * first / t.maximum;
    auto track = theme.palette.base;
    track.a *= grip.hover;
    if (grip.hover > 0)
      renderer.drawRectFilled(t.bounds, track, 4);
    renderer.drawRectFilled({x, y, width, t.length}, grip.face, width * .5f);
    renderer.drawRectBorderGradient({x, y, width, t.length}, util::colorLerp(grip.face, grip.mark, .35f), theme.palette.base, renderer.pixelSize(), width * .5f);
    if (grip.held > 0)
      renderer.drawRectFilled({x + width * .4f, y + t.length * .25f, width * .2f, t.length * .5f}, util::colorLerp(grip.face, grip.mark, grip.held), 1);
  }

private:
  Transition<float> m_fade;
  bool m_hovered{};
  std::optional<float> m_grab;
};
} // namespace glacier::detail
