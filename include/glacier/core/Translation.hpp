#pragma once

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
  void setPseudoTranslationEnabled(bool enabled);
  [[nodiscard]] bool pseudoTranslationEnabled() const noexcept { return m_pseudoEnabled; }
  Signal<> changed;

private:
  Paths m_files;
  std::vector<std::filesystem::file_time_type> m_times;
  TranslationCatalog m_catalog;
  mutable TranslationCatalog m_pseudo;
  bool m_pseudoEnabled{};
};

Translations& translations();
inline std::string tr(std::string_view source) { return translations().translate(source); }
template <typename... Args>
std::string trFormat(std::string_view source, Args&&... args) {
  return std::vformat(tr(source), std::make_format_args(args...));
}
} // namespace glacier
