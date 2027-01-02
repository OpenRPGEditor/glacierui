#include "glacier/widgets/containers/HeaderedGroupBox.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/core/FocusChain.hpp"

namespace glacier {
namespace {
constexpr float gkHeaderHeight = 22.F;
constexpr float gkPadding = 6.F;

void clearInput(Widget& widget) {
  widget.setFocused(false);
  widget.setPressed(false);
  widget.setHovered(false);
  for (const auto& child : widget.children()) {
    if (auto* item = dynamic_cast<Widget*>(child.get())) {
      clearInput(*item);
    }
  }
}
} // namespace

HeaderedGroupBox::HeaderedGroupBox(std::string title, Widget* parent)
: GroupBox(title, parent) {
  m_toggle = emplaceChild<CheckBox>(std::move(title));
  m_toggle->setIndicatorScale(.75f);
  m_toggle->setVisible(false);
  m_toggle->setChecked(true);
  m_toggle->toggled.connect([this](bool checked) {
    if (!checked) {
      for (const auto& child : children()) {
        if (auto* item = dynamic_cast<Widget*>(child.get()); item && item != m_toggle) {
          clearInput(*item);
        }
      }
    }

    toggled.emit(checked);
  });

  m_toggle->clicked.connect([this] {
    clicked.emit(isChecked());
  });
}

void HeaderedGroupBox::setTitle(std::string title) {
  GroupBox::setTitle(title);
  m_toggle->setText(std::move(title));
  setGeometry(geometry());
  updateGeometry();
}

void HeaderedGroupBox::setCheckable(bool enabled) {
  if (isCheckable() == enabled) {
    return;
  }

  clearInput(*m_toggle);
  m_toggle->setVisible(enabled);
  setGeometry(geometry());
  updateGeometry();
}

void HeaderedGroupBox::setChecked(bool checked) {
  if (isCheckable()) {
    m_toggle->setChecked(checked);
  }
}

bool HeaderedGroupBox::allowsChildInput(const Widget& child) const noexcept {
  return &child == m_toggle || !isCheckable() || isChecked();
}

void HeaderedGroupBox::setGeometry(const Rect& rect) {
  GroupBox::setGeometry(rect);
  if (m_inlineWidth > 0 && isCheckable()) {
    m_toggle->setGeometry({.x = rect.x + gkPadding, .y = rect.y, .width = m_inlineWidth - gkPadding, .height = rect.height});
    return;
  }

  if (isCheckable()) {
    m_toggle->setGeometry({.x = rect.x + (2 * gkPadding), .y = rect.y, .width = util::min(m_toggle->sizeHint().width, util::max(0.F, rect.width - (4 * gkPadding))), .height = gkHeaderHeight});
  }
}

bool HeaderedGroupBox::handleEvent(const render::InputEvent& event) {
  using enum render::InputEventType;
  if (!isCheckable() || !isVisible() || !isEnabled() || event.type == FocusLost) {
    clearInput(*m_toggle);
    return false;
  }

  const bool hit = m_toggle->geometry().contains({event.x, event.y});
  if (event.type == MouseLeave || event.type == MouseMove) {
    m_toggle->setHovered(event.type == MouseMove && hit);
    if (event.leftButtonHeld == false) {
      m_toggle->setPressed(false);
    }
  } else if (event.type == MouseDown && event.button == 1 && hit) {
    FocusChain(*this).handleEvent(event);
    m_toggle->setPressed(true);
    return true;
  } else if (event.type == MouseUp && event.button == 1 && m_toggle->isPressed()) {
    m_toggle->setPressed(false);
    if (hit) {
      m_toggle->click();
    }

    return true;
  } else if (event.type == KeyEscape) {
    m_toggle->setPressed(false);
  } else if ((event.type == KeySpace || event.type == KeyEnter) && m_toggle->isFocused()) {
    m_toggle->click();
    return true;
  }

  return false;
}

Rect HeaderedGroupBox::contentsRect() const noexcept {
  if (m_inlineWidth > 0) {
    return util::rectInset(geometry(), {m_inlineWidth, 1, 1, 1});
  }

  return util::rectInset(geometry(), {.left = gkPadding, .top = hasHeader() ? gkHeaderHeight + gkPadding : gkPadding, .right = gkPadding, .bottom = gkPadding});
}

Size HeaderedGroupBox::sizeHint() const {
  auto inner = Widget::sizeHint();
  inner.width = util::max(inner.width + (2 * gkPadding), (isCheckable() ? m_toggle->sizeHint().width : measureDefaultText(title()).width) + (6 * gkPadding));
  inner.height += (2 * gkPadding) + (!hasHeader() ? 0.F : gkHeaderHeight);
  return inner.expandedTo(minimumSize()).boundedTo(maximumSize());
}

void HeaderedGroupBox::paint(render::Renderer& renderer, const Theme& theme) {
  const auto& g = geometry();
  const auto& colors = theme.palette;
  const auto& metrics = theme.metrics;
  if (m_inlineWidth > 0) {
    renderer.drawRect(g, colors.windowBg, colors.border, metrics.cornerRadius, metrics.borderWidth);
    return;
  }

  const float offset = !hasHeader() ? 0.F : gkHeaderHeight / 2;
  auto body = util::rectInset(g, {0, offset, 0, 0});
  renderer.drawRect(body, colors.surface, colors.border, metrics.cornerRadius, metrics.borderWidth);
  if (!hasHeader() || g.width < 4 * gkPadding) {
    return;
  }

  const auto size = isCheckable() ? m_toggle->geometry().size() : renderer.measureText(title());
  const Rect header{.x = g.x + gkPadding, .y = g.y, .width = util::min(size.width + (2 * gkPadding), g.width - (2 * gkPadding)), .height = gkHeaderHeight};
  renderer.drawRect(header, colors.windowBg, colors.border, metrics.cornerRadius, metrics.borderWidth);
  if (isCheckable()) {
    return;
  }

  renderer.pushClipRect(header);
  renderer.drawText({.x = header.x + gkPadding, .y = header.y + ((gkHeaderHeight - size.height) / 2)}, title(), colors.textPrimary);
  renderer.popClipRect();
}
} // namespace glacier
