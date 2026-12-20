#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/util/Utilities.hpp"

namespace glacier {

LineEdit::LineEdit(std::string text, Widget* parent)
: Widget(parent)
, m_text(std::move(text)) {
  SizePolicy policy(SizePolicy::Expanding, SizePolicy::Fixed, SizePolicy::ControlType::LineEdit);
  setSizePolicy(policy);
}

void LineEdit::setText(std::string text) {
  if (m_text != text) {
    m_text = std::move(text);
    textChanged.emit(m_text);
    updateGeometry();
  }
}

Size LineEdit::sizeHint() const {
  const std::string_view sample = m_text.empty() ? std::string_view(m_placeholder) : std::string_view(m_text);
  const float preferredW = util::max(measureDefaultText(sample).width + 20.0f, 140.0f);
  const float preferredH = 28.0f;
  return Size{preferredW, preferredH}.expandedTo(minimumSize()).boundedTo(maximumSize());
}

void LineEdit::paint(render::Renderer& renderer, const Theme& theme) {
  if (isHovered() && isEnabled()) {
    renderer.requestCursor(Cursor::Shape::Text);
  }

  const WidgetState st = interactionState();
  const bool focused = isFocused() && isEnabled();
  const Color fill = isEnabled() ? theme.palette.base : theme.palette.windowBg;
  const Color border = focused                    ? theme.palette.focusBorder.value_or(theme.palette.accent)
                       : st == WidgetState::Hover ? theme.palette.hoverBorder.value_or(theme.palette.accentHover)
                                                  : theme.palette.border;
  const Rect& g = geometry();

  const Color textCol = (st == WidgetState::Disabled) ? theme.palette.textDisabled : (m_text.empty() ? theme.palette.textSecondary : theme.palette.viewText.value_or(theme.palette.textPrimary));
  const auto style = animatedStyle(renderer, theme, "LineEdit", {textCol, fill, border, theme.metrics.borderWidth * (focused ? 2.f : 1.f), theme.metrics.cornerRadius}, focused);
  renderer.drawRect(g, style.background, style.border, style.radius, style.borderWidth);
  const Rect inner = util::rectInset(g, Margins{theme.metrics.framePaddingX, 2.0f, theme.metrics.framePaddingX, 2.0f});
  const std::string_view display = m_text.empty() ? std::string_view(m_placeholder) : std::string_view(m_text);
  const Size textSize = renderer.measureText(display);
  const bool rtl = TextShaper::detectDirection(display) == TextDirection::RightToLeft;
  const float textX = rtl ? util::max(inner.x + 2.f, inner.right() - textSize.width) : inner.x;

  renderer.pushClipRect(inner);
  const Vec2 textPos{textX, util::centerTextInRect(inner, textSize).y};
  renderer.drawText(textPos, display, style.foreground);
  if (isFocused() && !m_readOnly && isEnabled()) {
    const float textW = m_text.empty() ? 0.0f : renderer.measureText(m_text).width;
    const float caretX = util::clamp(rtl ? textX - 2.f : inner.x + textW + 1.0f, inner.x, util::max(inner.x, inner.right() - 2.0f));
    const float caretH = util::max(10.0f, util::min(inner.height, renderer.measureText("M").height));
    const float caretY = util::rectCenter(inner).y - caretH * 0.5f;
    renderer.drawRectFilled({caretX, caretY, 1.5f, caretH}, theme.palette.accent, 0.0f);
  }

  renderer.popClipRect();
}

} // namespace glacier
