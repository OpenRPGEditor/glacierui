#include "glacier/core/Settings.hpp"

#include <fstream>
#include <sstream>

namespace glacier {

void Settings::setValue(std::string key, std::string value) { m_entries[std::move(key)] = std::move(value); }

std::string Settings::value(std::string_view key, std::string_view fallback) const {
  if (const auto it = m_entries.find(key); it != m_entries.end()) {
    return it->second;
  }
  return std::string(fallback);
}

bool Settings::contains(std::string_view key) const { return m_entries.find(key) != m_entries.end(); }

void Settings::remove(std::string_view key) {
  if (const auto it = m_entries.find(key); it != m_entries.end()) {
    m_entries.erase(it);
  }
}

void Settings::clear() { m_entries.clear(); }

std::string Settings::serialize() const {
  std::ostringstream oss;
  for (const auto& [key, val] : m_entries) {
    oss << key << '=' << val << '\n';
  }
  return oss.str();
}

void Settings::deserialize(std::string_view iniText) {
  std::istringstream iss{std::string(iniText)};
  std::string line;
  while (std::getline(iss, line)) {
    if (line.empty() || line.front() == '#' || line.front() == '[') {
      continue;
    }
    const std::size_t eq = line.find('=');
    if (eq == std::string::npos) {
      continue;
    }
    std::string key = line.substr(0, eq);
    std::string val = line.substr(eq + 1);
    m_entries[std::move(key)] = std::move(val);
  }
}

bool Settings::saveToFile(std::string_view path) const {
  std::ofstream out{std::string(path)};
  if (!out.is_open()) {
    return false;
  }
  out << serialize();
  return out.good();
}

bool Settings::loadFromFile(std::string_view path) {
  std::ifstream in{std::string(path)};
  if (!in.is_open()) {
    return false;
  }
  std::ostringstream oss;
  oss << in.rdbuf();
  deserialize(oss.str());
  return true;
}

} // namespace glacier
