#include "glacier/widgets/core/Widget.hpp"
#include "../../layout/SpringLayout.hpp"
#include "glacier/core/LayoutDirection.hpp"
#include "glacier/util/Utilities.hpp"

namespace glacier {

Widget::Widget(Widget* parent, std::string name)
: Object(parent, std::move(name)) {}

Widget* Widget::parentWidget() const noexcept {
  return dynamic_cast<Widget*>(parent());
}

LayoutDirection Widget::layoutDirection() const noexcept {
  const auto* root = this;
  for (const auto* widget = this; widget != nullptr; widget = widget->parentWidget()) {
    if (widget->m_direction != LayoutDirection::Auto) {
      return widget->m_direction;
    }

    root = widget;
  }

  return root->m_hostDirection == LayoutDirection::Auto ? glacier::layoutDirection() : root->m_hostDirection;
}

void Widget::setHostDirection(Widget& page, LayoutDirection direction) {
  if (page.m_hostDirection != direction) {
    page.m_hostDirection = direction;
    if (page.m_direction == LayoutDirection::Auto && page.parentWidget() == nullptr) {
      page.updateGeometry();
    }
  }
}

void Widget::setLayoutDirection(LayoutDirection direction) {
  if (m_direction != direction) {
    m_direction = direction;
    updateGeometry();
  }
}

bool Widget::isEnabled() const noexcept {
  for (auto* child = this; child;) {
    if (!child->m_enabled) {
      return false;
    }

    auto* owner = child->parentWidget();
    if (owner && !owner->allowsChildInput(*child)) {
      return false;
    }

    child = owner;
  }

  return true;
}

void Widget::setVisible(bool visible) noexcept {
  const bool before = isVisible();
  m_visible = visible;
  if (before != isVisible()) {
    updateGeometry();
    visibilityChanged.emit(isVisible());
  }
}

void Widget::setDeveloperHidden(bool hidden) {
  // Preserve the caller's requested visibility when switching modes.
  const bool before = isVisible();
  m_developerHidden = hidden;
  if (before != isVisible()) {
    updateGeometry();
    visibilityChanged.emit(isVisible());
  }
}

void Widget::setGeometry(const Rect& rect) {
  m_geometry = rect;
  if (m_layout) {
    m_layout->setGeometry(contentsRect());
  } else if (!children().empty()) {
    detail::arrangeSprings(*this);
  }
}

Size Widget::sizeHint() const {
  if (m_layout) {
    return m_layout->sizeHint().expandedTo(m_minimumSize).boundedTo(m_maximumSize);
  }

  return m_minimumSize;
}

Size Widget::minimumSizeHint() const {
  if (m_layout) {
    return m_layout->minimumSize().expandedTo(m_minimumSize).boundedTo(m_maximumSize);
  }

  return m_minimumSize;
}

void Widget::updateGeometry() {
  if (m_layout) {
    m_layout->invalidate();
  }

  if (Widget* p = parentWidget(); p && p->layout()) {
    p->layout()->invalidate();
  }
}

void Widget::adjustSize() {
  const Size hint = sizeHint().expandedTo(m_minimumSize).boundedTo(m_maximumSize);
  setGeometry({m_geometry.x, m_geometry.y, hint.width, hint.height});
}

void Widget::updateLayout() {
  if (!m_layout && !children().empty()) {
    detail::arrangeSprings(*this);
  }

  if (m_layout && m_layout->isDirty()) {
    m_layout->setGeometry(contentsRect());
  }

  for (const auto& child : children()) {
    if (auto* childWidget = dynamic_cast<Widget*>(child.get())) {
      childWidget->updateLayout();
    }
  }
}

void Widget::paintFocus(render::Renderer& renderer, const Theme& theme) {
  const auto radius = styled(theme, styleType(), {theme.palette.textPrimary, theme.palette.base, theme.palette.border, 1.f, theme.metrics.cornerRadius}, true).radius;
  renderer.drawRectBorder(geometry(), theme.palette.accent, 1.5f, radius);
}

void Widget::render(render::Renderer& renderer, const Theme& theme) {
  if (!isVisible()) {
    return;
  }

  if (m_layout && m_layout->isDirty()) {
    m_layout->setGeometry(contentsRect());
  }

  paint(renderer, theme);
  if (isFocused() && isEnabled() && styleType() != "LineEdit") {
    paintFocus(renderer, theme);
  }

  for (const auto& child : children()) {
    if (auto* childWidget = dynamic_cast<Widget*>(child.get())) {
      childWidget->render(renderer, theme);
    }
  }
}

ControlStyle Widget::animatedStyle(render::Renderer& renderer, const Theme& theme, std::string_view type, ControlStyle defaults, bool focused, bool checked) {
  const auto target = styled(theme, type, defaults, focused, checked);
  return m_transition.sample(target, renderer.frameTime(), renderer.transitionMs(), [](const ControlStyle& a, const ControlStyle& b, float t) {
    return ControlStyle{util::colorLerp(a.foreground, b.foreground, t), util::colorLerp(a.background, b.background, t), util::colorLerp(a.border, b.border, t),
                        util::lerp(a.borderWidth, b.borderWidth, t), util::lerp(a.radius, b.radius, t)};
  });
}

ControlStyle Widget::styled(const Theme& theme, std::string_view type, ControlStyle defaults, bool focused, bool checked) const {
  const StyleState state{isEnabled() && isHovered(), isEnabled() && isPressed(), !isEnabled(), isEnabled() && (focused || isFocused()), checked};
  if (state.disabled && (type == "LineEdit" || type == "SpinBox" || type == "DoubleSpinBox" || type == "TextEdit" || type == "ScriptEditor" || type == "ComboBox")) {
    const auto& palette = theme.palette;
    defaults.foreground = palette.textDisabled;
    defaults.background = util::colorLerp(palette.base, palette.windowBg, .75F);
    defaults.border = util::colorLerp(palette.border, defaults.background, .45F);
  }

  theme.styleSheet.apply(defaults, type, objectName(), state, this);
  const auto cascade = [&](auto&& self, const Widget* scope) -> void {
    if (auto* ancestor = scope->parentWidget()) {
      self(self, ancestor);
    }

    scope->m_styleSheet.apply(defaults, type, objectName(), state, this);
  };

  cascade(cascade, this);
  return defaults;
}

void Widget::paint(render::Renderer& renderer, const Theme& theme) {
  const auto style = styled(theme, styleType(), {theme.palette.textPrimary, Color::rgba(0, 0, 0, 0), theme.palette.border});
  if (style.background.a > 0 || style.borderWidth > 0) {
    renderer.drawRect(geometry(), style.background, style.border, style.radius, style.borderWidth);
  }
}

} // namespace glacier
