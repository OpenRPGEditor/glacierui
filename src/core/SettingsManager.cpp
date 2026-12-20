#include "glacier/core/SettingsManager.hpp"
#include "glacier/core/Application.hpp"

#include <cstdlib>
#ifdef _WIN32
#include <shlobj.h>
#elif defined(__APPLE__)
#import <Foundation/Foundation.h>
#endif

namespace glacier {

namespace {

std::string defaultEnvLookup(std::string_view name) {
  const std::string key(name);
  if (const char* value = std::getenv(key.c_str()); value != nullptr && value[0] != '\0') {
    return std::string(value);
  }
  return {};
}

std::string sanitizeSegment(std::string_view raw) {
  std::string out;
  out.reserve(raw.size());
  for (const char ch : raw) {
    if (ch == '/' || ch == '\\' || ch == ':' || ch == '*' || ch == '?' || ch == '"' || ch == '<' || ch == '>' || ch == '|') {
      out.push_back('_');
    } else {
      out.push_back(ch);
    }
  }
  return out == "." || out == ".." ? "_" : out;
}

void appendAppSegments(std::filesystem::path& path, std::string_view organizationName, std::string_view applicationName) {
  if (!organizationName.empty()) {
    path /= sanitizeSegment(organizationName);
  }
  path /= sanitizeSegment(applicationName.empty() ? std::string_view("GlacierUI") : applicationName);
}

} // namespace

ConfigPlatform SettingsManager::hostPlatform() noexcept {
#if defined(_WIN32)
  return ConfigPlatform::Windows;
#elif defined(__APPLE__)
  return ConfigPlatform::MacOS;
#else
  return ConfigPlatform::Linux;
#endif
}

std::filesystem::path SettingsManager::resolveConfigDirectory(ConfigPlatform platform, std::string_view applicationName, std::string_view organizationName, const EnvLookup& envLookup) {
  const EnvLookup lookup = envLookup ? envLookup : EnvLookup(defaultEnvLookup);
  std::filesystem::path base;

#ifdef _WIN32
  if (!envLookup && platform == ConfigPlatform::Windows) {
    PWSTR folder = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &folder))) {
      base = folder;
    }
    CoTaskMemFree(folder);
  }
#elif defined(__APPLE__)
  if (!envLookup && platform == ConfigPlatform::MacOS) {
    @autoreleasepool {
      NSURL* url = [[NSFileManager defaultManager] URLsForDirectory:NSApplicationSupportDirectory inDomains:NSUserDomainMask].firstObject;
      if (url) {
        base = url.fileSystemRepresentation;
      }
    }
  }
#endif
  if (!base.empty()) {
    appendAppSegments(base, organizationName, applicationName);
    return base;
  }
  switch (platform) {
  case ConfigPlatform::Windows: {
    if (const std::string appData = lookup("APPDATA"); !appData.empty()) {
      base = appData;
    } else if (const std::string localAppData = lookup("LOCALAPPDATA"); !localAppData.empty()) {
      base = localAppData;
    } else if (const std::string userProfile = lookup("USERPROFILE"); !userProfile.empty()) {
      base = std::filesystem::path(userProfile) / "AppData" / "Roaming";
    } else {
      base = std::filesystem::path(".") / "config";
    }
    break;
  }
  case ConfigPlatform::MacOS: {
    if (const std::string home = lookup("HOME"); !home.empty()) {
      base = std::filesystem::path(home) / "Library" / "Application Support";
    } else {
      base = std::filesystem::path(".") / "config";
    }
    break;
  }
  case ConfigPlatform::Linux: {
    if (const std::string xdg = lookup("XDG_CONFIG_HOME"); std::filesystem::path(xdg).is_absolute()) {
      base = xdg;
    } else if (const std::string home = lookup("HOME"); !home.empty()) {
      base = std::filesystem::path(home) / ".config";
    } else {
      base = std::filesystem::path(".") / "config";
    }
    break;
  }
  }

  appendAppSegments(base, organizationName, applicationName);
  return base;
}

SettingsManager::SettingsManager(std::string fileName)
: m_fileName(std::move(fileName)) {
  std::string appName = "GlacierUI";
  std::string orgName;
  if (const Application* app = Application::instance()) {
    if (!app->applicationName().empty()) {
      appName = std::string(app->applicationName());
    }
    orgName = std::string(app->organizationName());
  }
  m_configDirectory = resolveConfigDirectory(hostPlatform(), appName, orgName);
}

SettingsManager::SettingsManager(std::string applicationName, std::string organizationName, std::string fileName)
: m_configDirectory(resolveConfigDirectory(hostPlatform(), applicationName, organizationName))
, m_fileName(std::move(fileName)) {}

bool SettingsManager::load() { return m_settings.loadFromFile(settingsFilePath().string()); }

bool SettingsManager::save() const {
  std::error_code ec;
  if (!m_configDirectory.empty()) {
    std::filesystem::create_directories(m_configDirectory, ec);
    if (ec) {
      return false;
    }
  }
  return m_settings.saveToFile(settingsFilePath().string());
}

} // namespace glacier
