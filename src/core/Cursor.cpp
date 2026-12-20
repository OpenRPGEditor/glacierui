#include "glacier/core/Cursor.hpp"

namespace glacier {
void Cursor::popOverride() noexcept {
  if (!m_overrides.empty()) {
    m_overrides.pop_back();
  }
}

Cursor::Shape Cursor::shape() const noexcept {
  return m_overrides.empty() ? m_request.value_or(m_base) : m_overrides.back();
}
} // namespace glacier
