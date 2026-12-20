#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/util/Utilities.hpp"

namespace glacier {

CheckBox::CheckBox(std::string text, Widget* parent)
: AbstractButton(std::move(text), parent, true) {
  SizePolicy policy(SizePolicy::Preferred, SizePolicy::Fixed, SizePolicy::ControlType::CheckBox);
  setSizePolicy(policy);
}

Size CheckBox::sizeHint() const {
  const Size textSize = measureDefaultText(m_text);
  const float preferredW = util::max(textSize.width + 32.0f, 28.0f);
  const float preferredH = util::max(textSize.height + 2.0f, 24.0f);
  return Size{preferredW, preferredH}.expandedTo(minimumSize()).boundedTo(maximumSize());
}

void CheckBox::paintFocus(render::Renderer& renderer, const Theme& theme) {
  const auto g = geometry();
  renderer.drawRectBorder({g.x - 2, util::rectCenter(g).y - 11, 22, 22}, theme.palette.accent, 1.5f, theme.metrics.cornerRadius);
}

void CheckBox::paint(render::Renderer& renderer, const Theme& theme) {
  const WidgetState st = interactionState();
  const Rect& g = geometry();
  constexpr float kBoxSize = 18.0f;
  const float boxY = util::floor(util::rectCenter(g).y - kBoxSize * 0.5f);
  const Rect box{g.x, boxY, kBoxSize, kBoxSize};

  Color fill = m_checked ? theme.palette.accent : theme.palette.base;
  Color border = m_checked ? theme.palette.accent : theme.palette.border;
  Color textCol = theme.palette.textPrimary;
  if (st == WidgetState::Hover) {
    fill = m_checked ? theme.palette.accentHover : theme.palette.surfaceHover;
    border = theme.palette.accent;
  } else if (st == WidgetState::Active) {
    fill = theme.palette.surfaceActive;
    border = theme.palette.accentHover;
  } else if (st == WidgetState::Disabled) {
    fill = theme.palette.windowBg;
    border = theme.palette.border;
    textCol = theme.palette.textDisabled;
  }

  const auto style = animatedStyle(renderer, theme, "CheckBox", {textCol, fill, border, theme.metrics.borderWidth, theme.metrics.cornerRadius * .75f}, false, m_checked);
  renderer.drawRect(box, style.background, style.border, style.radius, style.borderWidth);

  const float opacity = m_mark.sample(m_checked ? 1.f : 0.f, renderer.frameTime(), renderer.transitionMs());
  if (opacity > 0.f) {
    Color markCol = (st == WidgetState::Disabled) ? theme.palette.textDisabled : render::Renderer::ensureReadableText(theme.palette.accentText, style.background);
    markCol.a *= opacity;
    renderer.drawCheckmark(box, markCol, 2.2f);
  }

  const Size textSize = renderer.measureText(m_text);
  const float textX = box.right() + 8.0f;
  const float textY = util::centerTextInRect(g, textSize).y;
  renderer.pushClipRect(util::rectFromMinMax({textX, g.y}, {g.right(), g.bottom()}));
  renderer.drawText({textX, textY}, m_text, style.foreground);
  renderer.popClipRect();
}

} // namespace glacier
