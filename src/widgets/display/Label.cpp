#include "glacier/widgets/display/Label.hpp"
#include "glacier/util/Utilities.hpp"

namespace glacier {

Label::Label(std::string text, Widget* parent)
: Widget(parent)
, m_text(std::move(text)) {
  SizePolicy policy(SizePolicy::Preferred, SizePolicy::Fixed, SizePolicy::ControlType::Label);
  setSizePolicy(policy);
}

void Label::setText(std::string text) {
  if (m_text != text) {
    m_text = std::move(text);
    textChanged.emit(m_text);
    updateGeometry();
  }
}

Size Label::sizeHint() const {
  const Size textSize = measureDefaultText(m_text);
  const float preferredW = textSize.width + 8.0f;
  const float preferredH = util::max(textSize.height + 2.0f, 22.0f);
  return Size{preferredW, preferredH}.expandedTo(minimumSize()).boundedTo(maximumSize());
}

void Label::paint(render::Renderer& renderer, const Theme& theme) {
  const Color color = isEnabled() ? theme.palette.textPrimary : theme.palette.textDisabled;
  const Rect& g = geometry();
  const Size textSize = renderer.measureText(m_text);
  const auto style = styled(theme, "Label", {color, Color::rgba(0, 0, 0, 0), theme.palette.border});
  if (style.background.a > 0 || style.borderWidth > 0) {
    renderer.drawRect(g, style.background, style.border, style.radius, style.borderWidth);
  }

  renderer.pushClipRect(g);
  renderer.drawText({g.x, util::centerTextInRect(g, textSize).y}, m_text, style.foreground);
  renderer.popClipRect();
}

} // namespace glacier
