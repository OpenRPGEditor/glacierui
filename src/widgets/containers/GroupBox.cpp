#include "glacier/widgets/containers/GroupBox.hpp"
#include "glacier/util/Utilities.hpp"

namespace glacier {

GroupBox::GroupBox(std::string title, Widget* parent)
: Widget(parent)
, m_title(std::move(title)) {
  SizePolicy policy(SizePolicy::Preferred, SizePolicy::Preferred, SizePolicy::ControlType::GroupBox);
  setSizePolicy(policy);
}

Rect GroupBox::contentsRect() const noexcept {
  const auto [header, body] = util::rectSplitVertical(geometry(), skTitleHeight, 0.0f);
  (void)header;
  return body;
}

void GroupBox::setGeometry(const Rect& rect) {
  Widget::setGeometry(rect);
}

Size GroupBox::sizeHint() const {
  const Size inner = Widget::sizeHint();
  const float titleW = measureDefaultText(m_title).width + 24.0f;
  return Size{util::max(inner.width, titleW), inner.height + skTitleHeight + 4.0f}.expandedTo(minimumSize()).boundedTo(maximumSize());
}

void GroupBox::paint(render::Renderer& renderer, const Theme& theme) {
  const Rect& g = geometry();
  renderer.drawDropShadow(g, theme.metrics.cornerRadius);
  renderer.drawRect(g, theme.palette.surface, theme.palette.border, theme.metrics.cornerRadius, theme.metrics.borderWidth);
  const auto [header, body] = util::rectSplitVertical(g, skTitleHeight, 0.0f);
  (void)body;
  renderer.pushClipRect(header);
  const Size titleSize = renderer.measureText(m_title);
  renderer.drawText({header.x + 10.0f, util::centerTextInRect(header, titleSize).y}, m_title, theme.palette.textSecondary);
  renderer.popClipRect();
}

} // namespace glacier
