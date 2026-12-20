#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/util/Utilities.hpp"

namespace glacier {

PushButton::PushButton(std::string text, Widget* parent)
: AbstractButton(std::move(text), parent, false) {
  SizePolicy policy(SizePolicy::Minimum, SizePolicy::Fixed, SizePolicy::ControlType::PushButton);
  setSizePolicy(policy);
}

void PushButton::setIcon(Image image) {
  if (m_icon != image) {
    m_icon = std::move(image);
    updateGeometry();
  }
}

void PushButton::setIconSize(Size size) {
  if (size.width > 0 && size.height > 0 && size != m_iconSize) {
    m_iconSize = size;
    updateGeometry();
  }
}

Size PushButton::contentSize(std::string_view text, const Image& icon, Size iconSize) {
  const Size label = measureDefaultText(text);
  const Size image = icon.fittedSize(iconSize);
  const float gap = !text.empty() && !icon.isNull() ? 6.f : 0.f;
  return {image.width + gap + label.width, util::max(image.height, label.height)};
}

void PushButton::drawContent(render::Renderer& renderer, const Rect& bounds, std::string_view text, const Image& icon, Size iconSize, Color ink, bool enabled) {
  const auto size = contentSize(text, icon, iconSize);
  auto origin = util::centerTextInRect(bounds, size);
  renderer.pushClipRect(bounds);
  if (!icon.isNull()) {
    const auto image = icon.fittedSize(iconSize.boundedTo({bounds.width, bounds.height}));
    renderer.drawImage({std::round(origin.x), std::round(bounds.y + (bounds.height - image.height) * .5f), image.width, image.height}, icon, enabled ? 1.f : .4f);
    origin.x += image.width + 6.f;
  }
  if (!text.empty()) {
    origin.y = util::centerTextInRect(bounds, renderer.measureText(text)).y;
    renderer.drawText(origin, text, ink);
  }
  renderer.popClipRect();
}

Size PushButton::sizeHint() const {
  const auto size = contentSize(m_text, m_icon, m_iconSize);
  const bool iconOnly = m_text.empty() && !m_icon.isNull();
  const float w = iconOnly ? util::max(28.f, size.width + 12.f) : util::max(64.f, size.width + 24.f);
  const float h = util::max(28.f, size.height + (iconOnly ? 12.f : 5.f));
  return Size{w, h}.expandedTo(minimumSize()).boundedTo(maximumSize());
}

void PushButton::paint(render::Renderer& renderer, const Theme& theme) {
  const WidgetState st = interactionState();
  Color fill = theme.palette.surface;
  Color border = theme.palette.border;
  Color textCol = theme.palette.textPrimary;
  switch (st) {
  case WidgetState::Idle:
    break;
  case WidgetState::Hover:
    fill = theme.palette.surfaceHover;
    border = theme.palette.accent;
    break;
  case WidgetState::Active:
    fill = theme.palette.accent;
    border = theme.palette.accentHover;
    textCol = theme.palette.accentText;
    break;
  case WidgetState::Disabled:
    fill = theme.palette.windowBg;
    textCol = theme.palette.textDisabled;
    break;
  }
  if (isChecked()) {
    fill = theme.palette.surfaceActive;
  }
  const Rect& g = geometry();
  const auto style = animatedStyle(renderer, theme, "PushButton", {textCol, fill, border, theme.metrics.borderWidth, theme.metrics.cornerRadius}, false, isChecked());
  renderer.drawRect(g, style.background, style.border, style.radius, style.borderWidth);

  drawContent(renderer, util::rectInset(g, Margins::uniform(2.f)), m_text, m_icon, m_iconSize, style.foreground, isEnabled());
}

} // namespace glacier
