#pragma once

#include "glacier/core/Settings.hpp"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>

namespace glacier {

enum class ConfigPlatform : std::uint8_t {
  Windows,
  MacOS,
  Linux,
};

// Manages JSON application configuration stored strictly in the platform's
// established user config folder (never the Windows Registry):
//   - Windows: %APPDATA%\<org>\<app> (fallback %LOCALAPPDATA%, %USERPROFILE%\AppData\Roaming)
//   - macOS:   ~/Library/Application Support/<org>/<app>
//   - Linux:   $XDG_CONFIG_HOME/<org>/<app> (fallback ~/.config/<org>/<app>)
class SettingsManager : public Settings {
public:
  using EnvLookup = std::function<std::string(std::string_view)>;

  explicit SettingsManager(std::string fileName = "settings.json");
  SettingsManager(std::string applicationName, std::string organizationName, std::string fileName = "settings.json");

  [[nodiscard]] static ConfigPlatform hostPlatform() noexcept;
  [[nodiscard]] static std::filesystem::path resolveConfigDirectory(ConfigPlatform platform, std::string_view applicationName, std::string_view organizationName = {}, const EnvLookup& envLookup = {});

  [[nodiscard]] const std::filesystem::path& configDirectory() const noexcept {
    return m_configDirectory;
  }

  void setConfigDirectory(std::filesystem::path directory) {
    m_configDirectory = std::move(directory);
  }

  [[nodiscard]] std::filesystem::path settingsFilePath() const {
    return m_configDirectory / m_fileName;
  }

  [[nodiscard]] std::string_view fileName() const noexcept {
    return m_fileName;
  }

  // Shared manager for applications that use one persistent settings tree.
  // A plain Settings object can hold transient state without filesystem access.
  [[nodiscard]] static SettingsManager& instance();

  [[nodiscard]] Settings& settings() noexcept {
    return *this;
  }

  [[nodiscard]] const Settings& settings() const noexcept {
    return *this;
  }

  bool load() {
    return load(settingsFilePath());
  }

  bool load(const std::filesystem::path& file);

  bool loadMerged(const std::filesystem::path& defaults) {
    return loadMerged(defaults, settingsFilePath());
  }

  bool loadMerged(const std::filesystem::path& defaults, const std::filesystem::path& user);

  bool save() const {
    return save(settingsFilePath());
  }

  bool save(const std::filesystem::path& file) const;

  bool saveForce() const {
    return saveForce(settingsFilePath());
  }

  bool saveForce(const std::filesystem::path& file) const;

private:
  std::filesystem::path m_configDirectory;
  std::string m_fileName;
  mutable std::filesystem::path m_savedFile;
};

} // namespace glacier
