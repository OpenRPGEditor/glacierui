#pragma once

#include <map>
#include <string>
#include <string_view>

namespace glacier {

// Lightweight QSettings-style INI key/value configuration store.
class Settings {
public:
  void setValue(std::string key, std::string value);
  [[nodiscard]] std::string value(std::string_view key, std::string_view fallback = {}) const;
  [[nodiscard]] bool contains(std::string_view key) const;
  void remove(std::string_view key);
  void clear();

  [[nodiscard]] std::string serialize() const;
  void deserialize(std::string_view iniText);

  bool saveToFile(std::string_view path) const;
  bool loadFromFile(std::string_view path);

private:
  std::map<std::string, std::string, std::less<>> m_entries;
};

} // namespace glacier
