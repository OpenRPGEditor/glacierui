#include "glacier/widgets/buttons/AbstractButton.hpp"

namespace glacier {
AbstractButton::AbstractButton(std::string text, Widget* parent, bool checkable)
: Widget(parent)
, m_text(std::move(text))
, m_checkable(checkable) {}

void AbstractButton::setText(std::string text) {
  if (m_text != text) {
    m_text = std::move(text);
    updateGeometry();
  }
}

void AbstractButton::setCheckable(bool enabled) {
  if (!enabled) {
    setChecked(false);
  }
  m_checkable = enabled;
}

void AbstractButton::setChecked(bool checked) {
  if (m_checkable && checked != m_checked) {
    m_checked = checked;
    toggled.emit(checked);
  }
}

void AbstractButton::click() {
  if (!isEnabled()) {
    return;
  }
  if (isCheckable()) {
    setChecked(nextChecked());
  }
  clicked.emit();
}
} // namespace glacier
