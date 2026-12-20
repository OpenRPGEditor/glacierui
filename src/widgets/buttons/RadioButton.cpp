#include "glacier/widgets/buttons/RadioButton.hpp"
#include "../core/Indicators.hpp"

namespace glacier {
void RadioButton::setChecked(bool checked) {
  if (checked && isCheckable() && parentWidget()) {
    for (auto& child : parentWidget()->children()) {
      auto* peer = dynamic_cast<RadioButton*>(child.get());
      if (peer && peer != this) {
        peer->setChecked(false);
      }
    }
  }
  AbstractButton::setChecked(checked);
}

Size RadioButton::sizeHint() const { return {measureDefaultText(m_text).width + 30, 26}; }

void RadioButton::paintFocus(render::Renderer& renderer, const Theme& theme) {
  const auto g = geometry();
  renderer.drawRectBorder({g.x - 2, util::rectCenter(g).y - 11, 22, 22}, theme.palette.accent, 1.5f, 11.f);
}

void RadioButton::paint(render::Renderer& renderer, const Theme& theme) {
  const auto& p = theme.palette;
  auto g = geometry();
  const auto style = animatedStyle(renderer, theme, "RadioButton", {isEnabled() ? p.textPrimary : p.textDisabled, p.base, isHovered() || isChecked() ? p.accent : p.border, 1, 9}, false, isChecked());
  Rect box{g.x, util::rectCenter(g).y - 9, 18, 18};
  renderer.pushClipRect(g);
  renderer.drawRect(box, style.background, style.border, style.radius, style.borderWidth);
  const float dot = m_dot.sample(isChecked() ? 1.f : 0.f, renderer.frameTime(), renderer.transitionMs());
  if (dot > 0) {
    detail::valueMarker(renderer, util::rectCenter(box), 7.6f * dot, isEnabled() ? style.border : p.textDisabled, style.background);
  }
  renderer.drawText({g.x + 25, util::centerTextInRect(g, renderer.measureText(m_text)).y}, m_text, style.foreground);
  renderer.popClipRect();
}
} // namespace glacier
