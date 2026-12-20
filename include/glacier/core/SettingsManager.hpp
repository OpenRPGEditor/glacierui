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

// Manages INI-based application configuration stored strictly in the platform's
// established user config folder (never the Windows Registry):
//   - Windows: %APPDATA%\<org>\<app> (fallback %LOCALAPPDATA%, %USERPROFILE%\AppData\Roaming)
//   - macOS:   ~/Library/Application Support/<org>/<app>
//   - Linux:   $XDG_CONFIG_HOME/<org>/<app> (fallback ~/.config/<org>/<app>)
class SettingsManager {
public:
  using EnvLookup = std::function<std::string(std::string_view)>;

  explicit SettingsManager(std::string fileName = "settings.ini");
  SettingsManager(std::string applicationName, std::string organizationName, std::string fileName = "settings.ini");

  [[nodiscard]] static ConfigPlatform hostPlatform() noexcept;
  [[nodiscard]] static std::filesystem::path resolveConfigDirectory(ConfigPlatform platform, std::string_view applicationName, std::string_view organizationName = {}, const EnvLookup& envLookup = {});

  [[nodiscard]] const std::filesystem::path& configDirectory() const noexcept { return m_configDirectory; }

  void setConfigDirectory(std::filesystem::path directory) { m_configDirectory = std::move(directory); }

  [[nodiscard]] std::filesystem::path settingsFilePath() const { return m_configDirectory / m_fileName; }

  [[nodiscard]] std::string_view fileName() const noexcept { return m_fileName; }

  [[nodiscard]] Settings& settings() noexcept { return m_settings; }

  [[nodiscard]] const Settings& settings() const noexcept { return m_settings; }

  bool load();
  bool save() const;

private:
  std::filesystem::path m_configDirectory;
  std::string m_fileName;
  Settings m_settings;
};

} // namespace glacier
