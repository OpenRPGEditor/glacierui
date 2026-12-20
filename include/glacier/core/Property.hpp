#pragma once

#include "glacier/core/Signal.hpp"

#include <utility>

namespace glacier {

// Reactive Qt-style property with automatic change notification.
template <typename T>
class Property {
public:
  explicit Property(T initialValue = T{})
  : m_value(std::move(initialValue)) {}

  [[nodiscard]] const T& value() const noexcept {
    return m_value;
  }

  [[nodiscard]] operator const T&() const noexcept {
    return m_value;
  }

  void setValue(const T& nextValue) {
    if (!(m_value == nextValue)) {
      m_value = nextValue;
      changed.emit(m_value);
    }
  }

  Signal<const T&> changed;

private:
  T m_value{};
};

} // namespace glacier
