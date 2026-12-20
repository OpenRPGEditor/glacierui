#include "glacier/widgets/bars/StatusBar.hpp"
#include "glacier/util/Utilities.hpp"
#include <cmath>

namespace glacier {

void StatusBar::paint(render::Renderer& renderer, const Theme& theme) {
  const Rect& g = geometry();
  renderer.drawRect(g, theme.palette.surface, theme.palette.border, 0.0f, 1.0f);
  const auto& p = theme.palette;
  const float radius = util::min(6.f, theme.metrics.cornerRadius);
  const auto section = [&](Rect bounds, std::string_view text) {
    if (bounds.width <= 0 || bounds.height <= 0) {
      return;
    }

    if (p.systemColors) {
      renderer.drawRect(bounds, p.base, p.border, radius, renderer.pixelSize());
    } else {
      renderer.drawRectFilled(bounds, util::colorLerp(p.surface, p.base, .55f), radius);
      renderer.drawRectBorderGradient(bounds, util::colorLerp(p.base, Color::fromHex(0), .24f), util::colorLerp(p.surface, p.textPrimary, .27f), renderer.pixelSize(), radius);
    }

    const auto inner = util::rectInset(bounds, Margins{7, 0, 7, 0});
    if (inner.width <= 0) {
      return;
    }

    renderer.pushClipRect(inner);
    renderer.drawText({inner.x, util::centerTextInRect(inner, renderer.measureText(text)).y}, text, p.textSecondary);
    renderer.popClipRect();
  };

  Rect remaining = util::rectInset(g, Margins{4, 2, 4, 2});
  for (auto it = m_sections.rbegin(); it != m_sections.rend(); ++it) {
    const float width = std::ceil(renderer.measureText(*it).width) + 16;
    if (width + 36 > remaining.width) {
      break;
    }

    remaining.width -= width;
    section({remaining.right(), remaining.y, width, remaining.height}, *it);
    remaining.width -= 4;
  }

  section(remaining, m_message);
}

} // namespace glacier
