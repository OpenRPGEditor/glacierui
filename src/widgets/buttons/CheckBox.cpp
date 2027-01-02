#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/util/Utilities.hpp"

#include <cmath>

namespace glacier {
namespace {
constexpr float gkIndicatorSize = 18.F;
}

void CheckBox::setIndicatorScale(float scale) {
  if (!std::isfinite(scale) || scale <= 0 || scale > 4 || m_indicatorScale == scale) {
    return;
  }

  m_indicatorScale = scale;
  updateGeometry();
}

Rect CheckBox::indicatorRect() const noexcept {
  const auto& bounds = geometry();
  const float size = gkIndicatorSize * m_indicatorScale;
  return {bounds.x, util::rectCenter(bounds).y - size * .5f, size, size};
}

CheckBox::CheckBox(std::string text, Widget* parent)
: AbstractButton(std::move(text), parent, true) {
  SizePolicy policy(SizePolicy::Preferred, SizePolicy::Fixed, SizePolicy::ControlType::CheckBox);
  setSizePolicy(policy);
}

void CheckBox::setTristate(bool enabled) {
  m_tristate = enabled;
  if (!enabled && m_partial) {
    setChecked(true);
  }
}

CheckState CheckBox::checkState() const noexcept {
  if (m_partial) {
    return CheckState::PartiallyChecked;
  }

  return isChecked() ? CheckState::Checked : CheckState::Unchecked;
}

void CheckBox::setCheckState(CheckState state) {
  if (!isCheckable() || state == checkState()) {
    return;
  }

  m_partial = state == CheckState::PartiallyChecked;
  if (m_partial) {
    m_tristate = true;
  }

  AbstractButton::setChecked(state != CheckState::Unchecked);
  // A toggled handler can change the state again before it returns.
  if (state == checkState()) {
    checkStateChanged.emit(state);
  }
}

void CheckBox::setChecked(bool checked) {
  setCheckState(checked ? CheckState::Checked : CheckState::Unchecked);
}

void CheckBox::nextCheckState() {
  if (!m_tristate) {
    AbstractButton::nextCheckState();
    return;
  }

  switch (checkState()) {
  case CheckState::Unchecked:
    setCheckState(CheckState::PartiallyChecked);
    break;
  case CheckState::PartiallyChecked:
    setCheckState(CheckState::Checked);
    break;
  case CheckState::Checked:
    setCheckState(CheckState::Unchecked);
    break;
  }
}

Size CheckBox::sizeHint() const {
  const Size textSize = captionSize(m_text);
  const float preferredW = util::max(textSize.width + ((gkIndicatorSize + 8.F) * m_indicatorScale) + 6.F, 28.0F);
  const float preferredH = util::max(textSize.height + 2.0F, util::max(24.F, (gkIndicatorSize * m_indicatorScale) + 6.F));
  return Size{preferredW, preferredH}.expandedTo(minimumSize()).boundedTo(maximumSize());
}

void CheckBox::paintFocus(render::Renderer& renderer, const Theme& theme) {
  const auto box = indicatorRect();
  const float gap = 2.f * m_indicatorScale;
  renderer.drawRectBorder({box.x - gap, box.y - gap, box.width + 2 * gap, box.height + 2 * gap}, theme.palette.focusBorder.value_or(theme.palette.accent), 1.5f * m_indicatorScale,
                          theme.metrics.cornerRadius * m_indicatorScale);
}

void CheckBox::paint(render::Renderer& renderer, const Theme& theme) {
  const WidgetState st = interactionState();
  const Rect& g = geometry();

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

  const auto style = animatedStyle(renderer, theme, "CheckBox", {textCol, fill, border, theme.metrics.borderWidth, theme.metrics.cornerRadius * .75f * m_indicatorScale}, false, m_checked);
  const auto box = indicatorRect();
  renderer.drawRect(box, style.background, style.border, style.radius, style.borderWidth);

  const float check = m_mark.sample(checkState() == CheckState::Checked ? 1.f : 0.f, renderer.frameTime(), renderer.transitionMs());
  const float dash = m_dash.sample(m_partial ? 1.f : 0.f, renderer.frameTime(), renderer.transitionMs());
  const auto ink = st == WidgetState::Disabled ? theme.palette.textDisabled : render::Renderer::ensureReadableText(theme.palette.accentText, style.background);
  if (check > 0.f) {
    auto color = ink;
    color.a *= check;
    renderer.drawCheckmark(box, color, 2.2f * m_indicatorScale);
  }

  if (dash > 0.f) {
    auto color = ink;
    color.a *= dash;
    const auto center = util::rectCenter(box);
    const float r = 1.25f * m_indicatorScale;
    renderer.drawRectFilled({center.x - 4 * r, center.y - r, 8 * r, 2 * r}, color, r);
  }

  const float textX = box.right() + 8.f * m_indicatorScale;
  drawCaption(renderer, util::rectFromMinMax({textX, g.y}, {g.right(), g.bottom()}), m_text, style.foreground, horizontalTextAlignment(), verticalTextAlignment());
}

} // namespace glacier
