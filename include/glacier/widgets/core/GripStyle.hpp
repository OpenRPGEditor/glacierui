#pragma once

#include "glacier/render/Renderer.hpp"
#include "glacier/util/Utilities.hpp"

namespace glacier::detail {
// A continuous idle -> hover -> held scale keeps interrupted fades smooth.
struct GripStyle {
  Color face;
  Color mark;
  float hover;
  float held;

  static GripStyle sample(render::Renderer& renderer, const Theme& theme, Transition<float>& fade, bool hovered, bool grabbed, Color border) {
    const auto& p = theme.palette;
    const float state = fade.sample(grabbed ? 2.f : hovered ? 1.f : 0.f, renderer.frameTime(), renderer.transitionMs());
    const float hover = util::saturate(state);
    const float held = util::saturate(state - 1);
    const auto idle = p.systemColors ? border : util::colorLerp(border, p.textPrimary, .27f);
    const auto hot = p.hoverBorder.value_or(util::colorLerp(idle, p.accent, .4f));
    const auto active = p.focusBorder.value_or(util::colorLerp(p.surface, p.accent, .56f));
    return {util::colorLerp(util::colorLerp(idle, hot, hover), active, held), util::colorLerp(p.textPrimary, p.accentText, held), hover, held};
  }

  // Center the visual ridge inside the larger interaction target.
  void paint(render::Renderer& renderer, Rect bounds, bool vertical) const {
    const float pixel = renderer.pixelSize();
    const float width = util::min(vertical ? bounds.width : bounds.height, std::round((2.f + hover + held) / pixel) * pixel);
    const auto center = util::rectCenter(bounds);
    const auto start = std::round(((vertical ? center.x : center.y) - width * .5f) / pixel) * pixel;
    const Rect rect = vertical ? Rect{start, bounds.y, width, bounds.height} : Rect{bounds.x, start, bounds.width, width};
    const float span = vertical ? rect.width : rect.height;
    if (span <= 0) {
      return;
    }

    const auto stripe = [&](float offset, float width, Color color) {
      const Rect area = vertical ? Rect{rect.x + offset, rect.y, width, rect.height} : Rect{rect.x, rect.y + offset, rect.width, width};
      renderer.drawRectFilled(area, color);
    };

    stripe(0, span, face);
    const float rim = util::min(pixel, span * .5f);
    stripe(0, rim, util::colorLerp(face, Color::fromHex(0xffffff), .18f + .14f * hover));
    stripe(span - rim, rim, util::colorLerp(face, Color::fromHex(0), .48f));
    if (held > 0) {
      stripe(span * .35f, span * .3f, util::colorLerp(face, mark, .76f * held));
    }
  }
};
} // namespace glacier::detail
