#include "glacier/core/Application.hpp"
#include "glacier/core/SettingsManager.hpp"
#include "glacier/core/Signal.hpp"
#include "glacier/core/Translation.hpp"
#include <cstdlib>
#if GLACIER_WITH_SDL3
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_locale.h>
#endif

namespace glacier {
Signal<bool>& Application::developerModeChanged() {
  static Signal<bool> changed;
  return changed;
}

void Application::setDeveloperMode(bool enabled) {
  if (sDeveloperMode == enabled) {
    return;
  }

  sDeveloperMode = enabled;
  developerModeChanged().emit(enabled);
}

namespace {
std::string preferredLocale() {
#if GLACIER_WITH_SDL3
  int count = 0;
  if (auto** locales = SDL_GetPreferredLocales(&count)) {
    std::string result;
    if (count && locales[0]->language) {
      result = locales[0]->language;
      if (locales[0]->country) {
        result += '_';
        result += locales[0]->country;
      }
    }

    SDL_free(locales);
    if (!result.empty()) {
      return result;
    }
  }
#endif
  for (auto* variable : {"LC_ALL", "LC_MESSAGES", "LANG"}) {
    if (const auto* locale = std::getenv(variable); locale && *locale) {
      return locale;
    }
  }

  return "en";
}

void loadTranslations(const std::string& name, const std::string& organization, std::initializer_list<std::string_view> catalogs) {
  SettingsManager settings(name, organization, "interface.json");
  settings.load();
  translations().setPseudoTranslationEnabled(settings.value("pseudo_translation") == "1");
  const std::string requested(settings.value("locale", preferredLocale()));
  if (requested.find_first_of("/\\:") != std::string::npos || requested.empty()) {
    return;
  }

  auto locale = requested.substr(0, requested.find_first_of(".@"));
  translations().setLocale(locale);
  const auto language = locale.substr(0, locale.find_first_of("_-"));
  Translations::Paths files;
  const auto add = [&](const std::filesystem::path& directory, const std::string& prefix) {
    const auto append = [&](const std::string& code) {
      std::error_code ec;
      auto file = directory / (prefix + code + ".mo");
      if (std::filesystem::is_regular_file(file, ec)) {
        files.push_back(std::move(file));
      }
    };

    append(language);
    if (locale != language) {
      append(locale);
    }

    if (requested != locale) {
      append(requested);
    }
  };

  const auto addDirectory = [&](const std::filesystem::path& directory) {
    add(directory, "glacier.");
    for (const auto catalog : catalogs) {
      if (catalog.empty() || catalog == "glacier" || catalog.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string_view::npos) {
        continue;
      }

      add(directory, std::string(catalog) + ".");
    }

    add(directory, "");
  };
#if GLACIER_WITH_SDL3
  if (const char* base = SDL_GetBasePath()) {
    addDirectory(std::filesystem::path(base) / "locales");
  }
#endif
  addDirectory(settings.configDirectory() / "locales");
  (void)translations().load(std::move(files));
}
} // namespace

Application::Application(std::string applicationName, std::string organizationName, std::string applicationVersion, std::initializer_list<std::string_view> catalogs)
: Object(nullptr, applicationName)
, m_applicationName(std::move(applicationName))
, m_organizationName(std::move(organizationName))
, m_applicationVersion(std::move(applicationVersion)) {
  if (!s_instance) {
    s_instance = this;
    loadTranslations(m_applicationName, m_organizationName, catalogs);
  }
}

Application::~Application() {
  if (s_instance == this) {
    s_instance = nullptr;
  }
}

std::string Application::deviceName() const {
  if (m_applicationName.empty()) {
    return "GlacierUI";
  }

  if (!m_organizationName.empty()) {
    return m_organizationName + " - " + m_applicationName;
  }

  return m_applicationName;
}

} // namespace glacier
