#include "glacier/widgets/windows/Window.hpp"
#include "../../layout/SpringLayout.hpp"
#include "glacier/util/Utilities.hpp"

namespace glacier {

Window::Window(std::string title, Rect initialBounds, Widget* parent)
: Widget(parent, title)
, m_title(std::move(title)) {
  setGeometry(initialBounds);
}

Rect Window::closeRect() const noexcept {
  const float side = TITLE_BAR_HEIGHT - 4;
  return {geometry().right() - side - 3, geometry().y + 2, side, side};
}

bool Window::handleTitleBar(const render::InputEvent& event) {
  using enum render::InputEventType;
  if (!isOpen() || !isVisible() || !isEnabled() || !isClosable()) {
    return false;
  }

  const bool inside = closeRect().contains({event.x, event.y});
  if (event.type == FocusLost || event.type == MouseLeave) {
    m_hotClose = m_pressClose = false;
  } else if (event.type == MouseMove) {
    m_hotClose = inside;
    if (event.leftButtonHeld == false) {
      m_pressClose = false;
    }

    return m_pressClose;
  } else if (event.type == MouseDown && event.button == 1 && inside) {
    m_hotClose = m_pressClose = true;
    return true;
  } else if (event.type == MouseUp && event.button == 1 && m_pressClose) {
    m_pressClose = false;
    m_hotClose = inside;
    if (inside) {
      closeFromTitleBar();
    }

    return true;
  }

  return false;
}

Rect Window::contentsRect() const noexcept {
  const auto [titleBar, content] = util::rectSplitVertical(geometry(), TITLE_BAR_HEIGHT, 0.0f);
  (void)titleBar;
  return content;
}

void Window::setGeometry(const Rect& rect) {
  Widget::setGeometry(rect);
}

Size Window::sizeHint() const {
  if (const Layout* l = layout()) {
    const Size inner = l->sizeHint();
    return Size{inner.width, inner.height + TITLE_BAR_HEIGHT}.expandedTo(minimumSize()).boundedTo(maximumSize());
  }

  return Widget::sizeHint();
}

Size Window::minimumSizeHint() const {
  if (const Layout* l = layout()) {
    const Size inner = l->minimumSize();
    return Size{inner.width, inner.height + TITLE_BAR_HEIGHT}.expandedTo(minimumSize()).boundedTo(maximumSize());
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
  const auto [titleBar, contentBounds] = util::rectSplitVertical(bounds, TITLE_BAR_HEIGHT, 0.0f);
  renderer.drawTitleBar(titleBar, theme.metrics.cornerRadius);
  const Size titleSize = renderer.measureText(m_title);
  auto caption = titleBar;
  if (m_closable) {
    const auto button = closeRect();
    caption.width = util::max(0.f, button.x - caption.x - 4);
    const float x = button.x + button.width * .5f;
    const float y = button.y + button.height * .5f;
    const float radius = m_pressClose && m_hotClose ? 9.f : 10.f;
    const auto ink = m_hotClose ? theme.palette.accentText : theme.palette.buttonText.value_or(theme.palette.textPrimary);
    renderer.drawRectFilled({x - radius, y - radius, radius * 2, radius * 2}, m_hotClose ? theme.palette.danger : theme.palette.surfaceHover, radius);
    const float arm = radius * .39f;
    for (const float sign : {-1.f, 1.f}) {
      renderer.drawLine({x - arm, y - sign * arm}, {x + arm, y + sign * arm}, ink, 2.f);
      for (const float end : {-arm, arm}) {
        renderer.drawRectFilled({x + end - 1, y + sign * end - 1, 2, 2}, ink, 1);
      }
    }
  }

  renderer.pushClipRect(caption);
  renderer.drawText({titleBar.x + 10.0f, util::centerTextInRect(titleBar, titleSize).y}, m_title, theme.palette.titleText.value_or(theme.palette.textPrimary));
  renderer.popClipRect();

  renderer.pushClipRect(contentBounds);
  if (Layout* l = layout(); l && l->isDirty()) {
    l->setGeometry(contentBounds);
  } else if (!l) {
    detail::arrangeSprings(*this);
  }

  for (const auto& child : children()) {
    if (auto* childWidget = dynamic_cast<Widget*>(child.get())) {
      childWidget->render(renderer, theme);
    }
  }

  renderer.popClipRect();
}

} // namespace glacier
