#pragma once

#include "glacier/core/LayoutDirection.hpp"

#include "glacier/core/Signal.hpp"
#include <filesystem>
#include <format>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace glacier {
using TranslationCatalog = std::map<std::string, std::string, std::less<>>;

namespace moloader {
// Merge a GNU MO file without changing the destination on failure.
[[nodiscard]] bool mergeBytes(std::string_view bytes, TranslationCatalog& destination);
[[nodiscard]] bool merge(const std::filesystem::path& file, TranslationCatalog& destination);
} // namespace moloader

// UI-thread service. Later catalogs override earlier ones.
class Translations {
public:
  using Paths = std::vector<std::filesystem::path>;
  [[nodiscard]] bool load(Paths files);
  [[nodiscard]] bool merge(const std::filesystem::path& file);
  [[nodiscard]] bool reload();
  [[nodiscard]] bool poll();
  [[nodiscard]] const char* lookup(const char* source) const;
  [[nodiscard]] std::string translate(std::string_view source) const;

  [[nodiscard]] const std::string& locale() const noexcept {
    return m_locale;
  }

  void setLocale(std::string locale);
  void setPseudoTranslationEnabled(bool enabled);

  [[nodiscard]] bool pseudoTranslationEnabled() const noexcept {
    return m_pseudoEnabled;
  }

  void setLayoutDirection(LayoutDirection direction);

  [[nodiscard]] LayoutDirection layoutDirection() const noexcept {
    return m_direction == LayoutDirection::Auto ? m_localeDirection : m_direction;
  }

  Signal<> changed;

private:
  LayoutDirection m_direction{LayoutDirection::Auto};
  LayoutDirection m_localeDirection{LayoutDirection::LeftToRight};
  std::string m_locale;
  Paths m_files;
  std::vector<std::filesystem::file_time_type> m_times;
  TranslationCatalog m_catalog;
  mutable TranslationCatalog m_pseudo;
  bool m_pseudoEnabled{};
};

Translations& translations();

// Mark a source string for extraction when translation is deferred until display.
constexpr const char* trKey(const char* source) noexcept {
  return source;
}

inline std::string tr(std::string_view source) {
  return translations().translate(source);
}

template <typename... Args>
std::string trFormat(std::string_view source, Args&&... args) {
  return std::vformat(tr(source), std::make_format_args(args...));
}
} // namespace glacier
