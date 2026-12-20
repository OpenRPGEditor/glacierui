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

  const EnvLookup lookup = envLookup ? envLookup : EnvLookup(defaultEnvLookup);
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

SettingsManager& SettingsManager::instance() {
  static SettingsManager manager;
  return manager;
}

bool SettingsManager::load(const std::filesystem::path& file) {
  // Only attempt migration when the requested JSON file is missing. A broken
  // JSON document must never silently roll the user back to an old INI.
  std::error_code error;
  auto source = file;
  if (file.extension() == ".json" && !std::filesystem::exists(file, error) && !error) {
    source.replace_extension(".ini");
  }

  if (!loadFromFile(source)) {
    return false;
  }

  m_savedFile = source;
  return true;
}

bool SettingsManager::loadMerged(const std::filesystem::path& defaults, const std::filesystem::path& user) {
  Settings merged;
  Settings overrides;
  if (!merged.loadFromFile(defaults) || !overrides.loadFromFile(user) || !merged.merge(overrides.getJson())) {
    return false;
  }

  settings() = std::move(merged);
  m_dirty = false;
  m_savedFile = user;
  return true;
}

bool SettingsManager::save(const std::filesystem::path& file) const {
  std::error_code error;
  if (!isDirty() && file == m_savedFile && std::filesystem::is_regular_file(file, error)) {
    return true;
  }

  return saveForce(file);
}

bool SettingsManager::saveForce(const std::filesystem::path& file) const {
  std::error_code error;
  if (file.has_parent_path()) {
    std::filesystem::create_directories(file.parent_path(), error);
  }

  if (error || !saveToFile(file)) {
    return false;
  }

  m_savedFile = file;
  return true;
}

} // namespace glacier
