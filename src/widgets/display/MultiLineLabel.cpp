#include "glacier/widgets/display/MultiLineLabel.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "widgets/input/PlainTextLayoutPriv.hpp"
#include <cstddef>
#include <memory>
#include <string>
#include <utility>

namespace glacier {

MultiLineLabel::MultiLineLabel(std::string text, Widget* parent)
: Widget(parent)
, m_text(std::move(text))
, m_lines(std::make_unique<detail::PlainTextLayout>(m_text)) {
  setSizePolicy({SizePolicy::Preferred, SizePolicy::Preferred, SizePolicy::ControlType::Label});
}

MultiLineLabel::~MultiLineLabel() = default;

void MultiLineLabel::setText(std::string text) {
  if (m_text == text) {
    return;
  }

  m_text = std::move(text);
  m_lines->reset();
  updateGeometry();
  textChanged.emit(m_text);
}

void MultiLineLabel::setWordWrap(bool enabled) {
  if (m_wrap != enabled) {
    m_wrap = enabled;
    updateGeometry();
  }
}

void MultiLineLabel::setScrollable(bool enabled) {
  if (m_scrollable != enabled) {
    m_scrollable = enabled;
    setTabStop(enabled);
    if (!enabled) {
      setFocused(false);
    }

    m_lines->reset();
    updateGeometry();
  }
}

detail::PlainTextLayout& MultiLineLabel::lines() const {
  m_lines->format(geometry().inset(Margins::uniform(2)), m_wrap, m_scrollable, isRightToLeft());
  return *m_lines;
}

size_t MultiLineLabel::lineCount() const {
  return lines().count();
}

size_t MultiLineLabel::firstVisibleLine() const {
  return lines().first();
}

Size MultiLineLabel::sizeHint() const {
  const float width = geometry().width > 4 ? geometry().width - 4 : 420.F;
  detail::PlainTextLayout layout(m_text);
  layout.format({.x = 0, .y = 0, .width = width, .height = 0}, m_wrap, false, isRightToLeft());
  const auto count = m_scrollable ? util::min(static_cast<size_t>(8), layout.count()) : layout.count();
  const float gutter = count == layout.count() ? 0 : 14.F;
  return Size{.width = layout.width() + gutter + 4, .height = (static_cast<float>(count) * layout.height()) + 4}.expandedTo(minimumSize()).boundedTo(maximumSize());
}

bool MultiLineLabel::handleEvent(const render::InputEvent& event) {
  using enum render::InputEventType;
  if (!isEnabled() || !isVisible() || !m_scrollable) {
    return false;
  }

  if (event.type == MouseMove || event.type == MouseDown) {
    setHovered(geometry().contains({.x = event.x, .y = event.y}));
  } else if (event.type == MouseLeave || event.type == FocusLost) {
    setHovered(false);
  }

  if (event.type == FocusLost) {
    setFocused(false);
  } else if (event.type == MouseDown && event.button == 1) {
    setFocused(isHovered());
  }

  auto& layout = lines();
  if (layout.scroll(event, isHovered())) {
    return true;
  }

  if (!isFocused()) {
    return false;
  }

  switch (event.type) {
  case KeyHome:
    layout.scrollBy(-static_cast<int>(layout.count()));
    break;
  case KeyEnd:
    layout.scrollBy(static_cast<int>(layout.count()));
    break;
  case KeyUp:
    layout.scrollBy(-1);
    break;
  case KeyDown:
    layout.scrollBy(1);
    break;
  default:
    return event.type == MouseDown && event.button == 1;
  }

  return true;
}

void MultiLineLabel::paint(render::Renderer& renderer, const Theme& theme) {
  const auto& palette = theme.palette;
  const auto color = isEnabled() ? palette.textPrimary : palette.textDisabled;
  const auto style = styled(theme, styleType(), {.foreground = color, .background = {.r = 0, .g = 0, .b = 0, .a = 0}, .border = palette.border}, isFocused());
  if (style.background.a > 0 || style.borderWidth > 0) {
    renderer.drawRect(geometry(), style.background, style.border, style.radius, style.borderWidth);
  }

  lines().paint(renderer, theme, style.foreground, {}, 0, false);
}
} // namespace glacier
