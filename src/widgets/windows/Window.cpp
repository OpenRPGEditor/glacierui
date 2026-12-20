#include "glacier/widgets/windows/Window.hpp"
#include "glacier/util/Utilities.hpp"

namespace glacier {

Window::Window(std::string title, Rect initialBounds, Widget* parent)
: Widget(parent, title)
, m_title(std::move(title)) {
  setGeometry(initialBounds);
}

Rect Window::contentsRect() const noexcept {
  const auto [titleBar, content] = util::rectSplitVertical(geometry(), kTitleBarHeight, 0.0f);
  (void)titleBar;
  return content;
}

void Window::setGeometry(const Rect& rect) { Widget::setGeometry(rect); }

Size Window::sizeHint() const {
  if (const Layout* l = layout()) {
    const Size inner = l->sizeHint();
    return Size{inner.width, inner.height + kTitleBarHeight}.expandedTo(minimumSize()).boundedTo(maximumSize());
  }
  return Widget::sizeHint();
}

Size Window::minimumSizeHint() const {
  if (const Layout* l = layout()) {
    const Size inner = l->minimumSize();
    return Size{inner.width, inner.height + kTitleBarHeight}.expandedTo(minimumSize()).boundedTo(maximumSize());
  }
  return Widget::minimumSizeHint();
}

void Window::render(render::Renderer& renderer, const Theme& theme) {
  if (!isVisible() || !m_open) {
    return;
  }
  const Rect& bounds = geometry();
  renderer.drawDropShadow(bounds, theme.metrics.cornerRadius);
  renderer.drawRect(bounds, theme.palette.windowBg, theme.palette.border, theme.metrics.cornerRadius, theme.metrics.borderWidth);
  const auto [titleBar, contentBounds] = util::rectSplitVertical(bounds, kTitleBarHeight, 0.0f);
  renderer.drawTitleBar(titleBar, theme.metrics.cornerRadius);
  const Size titleSize = renderer.measureText(m_title);
  renderer.pushClipRect(titleBar);
  renderer.drawText({titleBar.x + 10.0f, util::centerTextInRect(titleBar, titleSize).y}, m_title, theme.palette.titleText.value_or(theme.palette.textPrimary));
  renderer.popClipRect();

  renderer.pushClipRect(contentBounds);
  if (Layout* l = layout(); l && l->isDirty()) {
    l->setGeometry(contentBounds);
  }
  for (const auto& child : children()) {
    if (auto* childWidget = dynamic_cast<Widget*>(child.get())) {
      childWidget->render(renderer, theme);
    }
  }
  renderer.popClipRect();
}

} // namespace glacier
