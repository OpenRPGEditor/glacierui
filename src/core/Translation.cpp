#include "glacier/core/Translation.hpp"
#include "glacier/core/LayoutDirection.hpp"

namespace glacier {
namespace {
// Preserve UTF-8, placeholders, tags and keyboard mnemonics. Accented vowels
// make missing labels visible without touching interpolated project data.
std::string pseudoTranslate(std::string_view source) {
  if (source.empty()) {
    return {};
  }

  std::string result = "[";
  constexpr std::string_view vowels = "aeiouAEIOU";
  constexpr std::string_view replacements[] = {"à", "ë", "ï", "ô", "ü", "Å", "É", "Î", "Ö", "Û"};
  for (size_t i = 0; i < source.size(); ++i) {
    const auto c = source[i];
    if (c == '{' || c == '<') {
      const auto end = source.find(c == '{' ? '}' : '>', i + 1);
      if (end != source.npos) {
        result += source.substr(i, end - i + 1);
        i = end;
        continue;
      }
    }

    if (c == '%' && i + 1 < source.size()) {
      auto end = source.find_first_not_of("0123456789$-+# .*hljztL", i + 1);
      if (end != source.npos && std::string_view("diouxXfFeEgGaAcspn%").contains(source[end])) {
        result += source.substr(i, end - i + 1);
        i = end;
        continue;
      }
    }

    const auto index = vowels.find(c);
    if (index == vowels.npos || (i && source[i - 1] == '&')) {
      result += c;
    } else {
      result += replacements[index];
    }
  }

  return result + ']';
}
} // namespace

void Translations::setLocale(std::string locale) {
  if (locale == m_locale) {
    return;
  }

  m_localeDirection = localeDirection(locale);
  m_locale = std::move(locale);
  changed.emit();
}

void Translations::setLayoutDirection(LayoutDirection direction) {
  const auto previous = layoutDirection();
  m_direction = direction;
  if (layoutDirection() != previous) {
    changed.emit();
  }
}

void Translations::setPseudoTranslationEnabled(bool enabled) {
  if (enabled == m_pseudoEnabled) {
    return;
  }

  m_pseudoEnabled = enabled;
  m_pseudo.clear();
  changed.emit();
}

Translations& translations() {
  static Translations instance;
  return instance;
}

bool Translations::load(Paths files) {
  TranslationCatalog next;
  std::vector<std::filesystem::file_time_type> times;
  for (const auto& file : files) {
    std::error_code error;
    times.push_back(std::filesystem::last_write_time(file, error));
    if (error || !moloader::merge(file, next)) {
      return false;
    }
  }

  m_files = std::move(files);
  m_times = std::move(times);
  m_catalog.swap(next);
  m_pseudo.clear();
  changed.emit();
  return true;
}

bool Translations::merge(const std::filesystem::path& file) {
  auto files = m_files;
  files.push_back(file);
  return load(std::move(files));
}

bool Translations::reload() {
  return load(m_files);
}

bool Translations::poll() {
  for (size_t i = 0; i < m_files.size(); ++i) {
    std::error_code error;
    const auto time = std::filesystem::last_write_time(m_files[i], error);
    if (!error && time != m_times[i]) {
      return reload();
    }
  }

  return false;
}

const char* Translations::lookup(const char* source) const {
  if (!source) {
    return nullptr;
  }

  const auto it = m_catalog.find(source);
  if (it != m_catalog.end()) {
    return it->second.c_str();
  }

  if (!m_pseudoEnabled) {
    return source;
  }

  auto [entry, inserted] = m_pseudo.try_emplace(source);
  if (inserted) {
    entry->second = pseudoTranslate(source);
  }

  return entry->second.c_str();
}

std::string Translations::translate(std::string_view source) const {
  const auto it = m_catalog.find(source);
  if (it != m_catalog.end()) {
    return it->second;
  }

  return m_pseudoEnabled ? pseudoTranslate(source) : std::string(source);
}
} // namespace glacier
