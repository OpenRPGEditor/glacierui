#pragma once

#include "glacier/core/Types.hpp"

#include <cstdint>
#include <string>
#include <variant>

namespace glacier {

using VariantStorage = std::variant<std::monostate, bool, int, std::int64_t, float, double, std::string, Vec2, Size, Rect, Color>;

class Variant {
public:
  Variant() = default;

  template <typename T>
  explicit(false) Variant(T value)
  : m_value(std::move(value)) {}

  [[nodiscard]] bool isValid() const noexcept {
    return !std::holds_alternative<std::monostate>(m_value);
  }

  template <typename T>
  [[nodiscard]] bool is() const noexcept {
    return std::holds_alternative<T>(m_value);
  }

  template <typename T>
  [[nodiscard]] T valueOr(const T& fallback) const {
    if (const auto* ptr = std::get_if<T>(&m_value)) {
      return *ptr;
    }

    return fallback;
  }

  [[nodiscard]] bool operator==(const Variant& rhs) const = default;

private:
  VariantStorage m_value{};
};

} // namespace glacier
