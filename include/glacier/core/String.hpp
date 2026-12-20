#pragma once

#include "glacier/core/Translation.hpp"
#include <utility>

namespace glacier {
// Keep the source separate from its presentation so a locale change is
// reversible. File names and user input are literal unless explicitly marked.
class String {
public:
  String() = default;

  explicit String(std::string_view text)
  : m_source(text) {}

  [[nodiscard]] static String tr(std::string_view source) {
    String text(source);
    text.m_translate = true;
    return text;
  }

  [[nodiscard]] bool isTranslatable() const noexcept {
    return m_translate;
  }

  [[nodiscard]] std::string_view source() const noexcept {
    return m_source;
  }

  [[nodiscard]] bool empty() const noexcept {
    return m_source.empty();
  }

  [[nodiscard]] std::string str() const {
    return m_translate ? glacier::tr(m_source) : m_source;
  }

  operator std::string() const {
    return str();
  }

  template <typename... Args>
  [[nodiscard]] std::string format(Args&&... args) const {
    return std::vformat(str(), std::make_format_args(args...));
  }

  // Retain the connection for the lifetime of the receiving control.
  [[nodiscard]] ScopedConnection bind(std::function<void(std::string)> apply) const {
    apply(str());
    if (!m_translate) {
      return {};
    }

    return translations().changed.connectScoped([text = *this, apply = std::move(apply)] {
      apply(text.str());
    });
  }

private:
  std::string m_source;
  bool m_translate{};
};
} // namespace glacier
