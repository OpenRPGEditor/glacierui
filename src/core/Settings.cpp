#include "glacier/core/Settings.hpp"

#include <charconv>
#include <chrono>
#include <fstream>
#include <optional>
#include <sstream>
#include <vector>

namespace glacier {
namespace {
using Json = Settings::Json;
namespace fs = std::filesystem;

struct Segment {
  std::string_view key;
  std::optional<size_t> index;
};

std::vector<Segment> segments(std::string_view path) {
  std::vector<Segment> result;
  while (!path.empty()) {
    const auto key = path.substr(0, path.find('/'));
    path.remove_prefix(key.size());
    if (!path.empty()) {
      path.remove_prefix(1);
    }

    if (key.empty()) {
      continue;
    }

    Segment part{key, {}};
    if (!result.empty() && key.find_first_not_of("0123456789") == key.npos) {
      size_t index{};
      const auto converted = std::from_chars(key.data(), key.data() + key.size(), index);
      if (converted.ec != std::errc{}) {
        return {};
      }

      part.index = index;
    }

    result.push_back(part);
  }

  return result;
}

const Json* child(const Json& parent, const Segment& part) {
  if (parent.is_array() && part.index && *part.index < parent.size()) {
    return &parent[*part.index];
  }

  if (parent.is_object()) {
    const auto found = parent.find(part.key);
    if (found != parent.end()) {
      return &*found;
    }
  }

  return nullptr;
}

bool sameValue(const Json& a, const Json& b) {
  return a == b && (a.type() == b.type() || (a.is_number_integer() && b.is_number_integer()));
}

bool readIni(std::string_view text, Settings& result) {
  std::istringstream input{std::string(text)};
  std::string line;
  while (std::getline(input, line)) {
    if (line.ends_with('\r')) {
      line.pop_back();
    }

    if (line.empty() || line.front() == '#' || line.front() == ';' || line.front() == '[') {
      continue;
    }

    const auto separator = line.find('=');
    if (separator == line.npos || !result.setValue(line.substr(0, separator), line.substr(separator + 1))) {
      return false;
    }
  }

  return !input.bad();
}
} // namespace

const Settings::Json* Settings::lookup(std::string_view path) const {
  const auto parts = segments(path);
  if (parts.empty()) {
    return nullptr;
  }

  const auto* current = &m_entries;
  for (const auto& part : parts) {
    current = child(*current, part);
    if (!current) {
      return nullptr;
    }
  }

  return current;
}

Settings::Json* Settings::ensure(std::string_view path) {
  const auto parts = segments(path);
  if (parts.empty()) {
    return nullptr;
  }

  // Validate the full path before adding any keys. A typo must not turn an
  // existing scalar into an object or allocate an unbounded sparse array.
  const Json* existing = &m_entries;
  for (const auto& part : parts) {
    if (existing && !existing->is_null() && !existing->is_object() && !(existing->is_array() && part.index)) {
      return nullptr;
    }

    if (part.index && *part.index >= 65536 && (!existing || existing->is_null() || (existing->is_array() && *part.index >= existing->size()))) {
      return nullptr;
    }

    existing = existing ? child(*existing, part) : nullptr;
  }

  auto* current = &m_entries;
  for (const auto& part : parts) {
    if (part.index && !current->is_object()) {
      current = &(*current)[*part.index];
    } else {
      current = &(*current)[std::string(part.key)];
    }
  }

  if (!existing) {
    m_dirty = true;
  }

  return current;
}

bool Settings::setValue(std::string_view path, Json value) {
  auto* entry = ensure(path);
  if (!entry) {
    return false;
  }

  if (!sameValue(*entry, value)) {
    *entry = std::move(value);
    m_dirty = true;
  }

  return true;
}

bool Settings::appendValue(std::string_view path, Json value) {
  auto* entry = ensure(path);
  if (!entry || (!entry->is_array() && !entry->is_null())) {
    return false;
  }

  entry->push_back(std::move(value));
  m_dirty = true;
  return true;
}

size_t Settings::getArraySize(std::string_view path) const {
  const auto* array = lookup(path);
  return array && array->is_array() ? array->size() : 0;
}

std::string Settings::value(std::string_view key, std::string_view fallback) const {
  if (const auto* item = lookup(key)) {
    if (item->is_string()) {
      return item->get<std::string>();
    }

    if (item->is_boolean()) {
      return item->get<bool>() ? "1" : "0";
    }

    if (item->is_number()) {
      return item->dump();
    }
  }

  return std::string(fallback);
}

bool Settings::contains(std::string_view key) const {
  return lookup(key) != nullptr;
}

void Settings::remove(std::string_view path) {
  if (!contains(path)) {
    return;
  }

  const auto parts = segments(path);
  auto* parent = &m_entries;
  for (size_t i = 0; i + 1 < parts.size(); ++i) {
    parent = parent->is_array() ? &(*parent)[*parts[i].index] : &(*parent)[std::string(parts[i].key)];
  }

  if (parent->is_array()) {
    parent->erase(*parts.back().index);
  } else {
    parent->erase(std::string(parts.back().key));
  }

  m_dirty = true;
}

void Settings::clear() {
  if (!m_entries.empty()) {
    m_entries.clear();
    m_dirty = true;
  }
}

bool Settings::merge(const Json& overrides) {
  if (!overrides.is_object()) {
    return false;
  }

  Json merged = m_entries;
  const auto combine = [](auto&& self, Json& object, const Json& values) -> void {
    for (const auto& [key, value] : values.items()) {
      auto& entry = object[key];
      if (entry.is_object() && value.is_object()) {
        self(self, entry, value);
      } else {
        entry = value;
      }
    }
  };

  combine(combine, merged, overrides);
  if (merged != m_entries) {
    m_entries = std::move(merged);
    m_dirty = true;
  }

  return true;
}

std::string Settings::serialize() const {
  return m_entries.dump(2, ' ', false, Json::error_handler_t::replace) + '\n';
}

bool Settings::deserialize(std::string_view text) {
  if (text.find('\0') != text.npos) {
    return false;
  }

  auto parsed = Json::parse(text, nullptr, false);
  if (!parsed.is_object()) {
    return false;
  }

  m_entries = std::move(parsed);
  m_dirty = false;
  return true;
}

bool Settings::saveToFile(const fs::path& path) const {
  const auto bytes = serialize();
  if (Json::parse(bytes, nullptr, false) != m_entries) {
    return false;
  }

  auto temporary = path;
  temporary += ".tmp-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
  std::ofstream output(temporary, std::ios::binary | std::ios::noreplace);
  if (!output) {
    return false;
  }

  output.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  output.close();
  std::error_code error;
  if (output) {
    fs::rename(temporary, path, error);
  }

  if (!output || error) {
    fs::remove(temporary, error);
    return false;
  }

  m_dirty = false;
  return true;
}

bool Settings::loadFromFile(const fs::path& path) {
  std::ifstream input(path, std::ios::binary);
  if (!input) {
    return false;
  }

  std::ostringstream stream;
  stream << input.rdbuf();
  if (input.bad() || stream.bad()) {
    return false;
  }

  const auto text = stream.view();
  const auto first = text.find_first_not_of(" \t\r\n");
  if (path.extension() != ".ini" || (first != text.npos && text[first] == '{')) {
    return deserialize(text);
  }

  Settings legacy;
  if (text.find('\0') != text.npos || !readIni(text, legacy)) {
    return false;
  }

  *this = std::move(legacy);
  m_dirty = true;
  return true;
}
} // namespace glacier
