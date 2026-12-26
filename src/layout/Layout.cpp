#include "glacier/layout/Layout.hpp"
#include "glacier/core/Font.hpp"
#include "glacier/core/LayoutDirection.hpp"
#include "glacier/widgets/core/Widget.hpp"

namespace glacier {

bool Layout::isRightToLeft() const noexcept {
  return m_owner != nullptr ? m_owner->isRightToLeft() : glacier::isRightToLeft();
}

bool Layout::isDirty() const noexcept {
  return m_dirty || m_rtl != isRightToLeft() || m_metricsRevision != FontManager::current().metricsRevision();
}

void Layout::markClean() noexcept {
  m_metricsRevision = FontManager::current().metricsRevision();
  m_rtl = isRightToLeft();
  m_dirty = false;
}

void Layout::invalidate() noexcept {
  m_dirty = true;
  if (m_owner) {
    if (Widget* parent = m_owner->parentWidget(); parent && parent->layout()) {
      parent->layout()->invalidate();
    }
  }
}

void Layout::activate() {
  if (!m_owner) {
    return;
  }

  const Size minSz = minimumSize();
  const Size maxSz = maximumSize();
  const Size hintSz = sizeHint();

  switch (m_sizeConstraint) {
  case SizeConstraint::SetDefaultConstraint:
    m_owner->setMinimumSize(m_owner->minimumSize().expandedTo(minSz));
    break;
  case SizeConstraint::SetNoConstraint:
    break;
  case SizeConstraint::SetMinimumSize:
    m_owner->setMinimumSize(minSz);
    break;
  case SizeConstraint::SetFixedSize:
    m_owner->setFixedSize(hintSz);
    break;
  case SizeConstraint::SetMaximumSize:
    m_owner->setMaximumSize(maxSz);
    break;
  case SizeConstraint::SetMinAndMaxSize:
    m_owner->setMinimumSize(minSz);
    m_owner->setMaximumSize(maxSz);
    break;
  }

  setGeometry(m_owner->contentsRect());
}

} // namespace glacier
