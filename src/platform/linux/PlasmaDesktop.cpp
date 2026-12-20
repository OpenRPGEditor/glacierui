#include "Freedesktop.hpp"
#include "glacier/util/Utilities.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string_view>
#if defined(GLACIER_HAVE_GIO)
#include <gio/gio.h>
#endif

namespace glacier::platform {
namespace {
struct Entry {
  const char* group;
  const char* key;
  std::optional<Color> color{};
};

std::string_view trim(std::string_view value) {
  constexpr auto spaces = " \r\t";
  const auto start = value.find_first_not_of(spaces);
  if (start == std::string_view::npos) {
    return {};
  }

  return value.substr(start, value.find_last_not_of(spaces) - start + 1);
}

std::optional<Color> parseColor(std::string_view value) {
  std::array<unsigned, 4> channels{0, 0, 0, 255};
  for (size_t i = 0; i < channels.size(); ++i) {
    const auto comma = value.find(',');
    const auto component = trim(value.substr(0, comma));
    if (component.empty()) {
      return {};
    }

    const auto last = component.data() + component.size();
    const auto [end, error] = std::from_chars(component.data(), last, channels[i]);
    if (error != std::errc{} || end != last || channels[i] > 255) {
      return {};
    }

    if (comma == std::string_view::npos) {
      if (i < 2) {
        return {};
      }

      return Color::fromHex((channels[0] << 16) | (channels[1] << 8) | channels[2], channels[3] / 255.f);
    }

    value.remove_prefix(comma + 1);
  }

  return {};
}

#if defined(GLACIER_HAVE_GIO)
void readPortal(auto& entries) {
  if (!g_getenv("DBUS_SESSION_BUS_ADDRESS")) {
    return;
  }

  auto* bus = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, nullptr);
  if (!bus) {
    return;
  }

  const char* groups[] = {"org.kde.kdeglobals.Colors:*", "org.kde.kdeglobals.WM", nullptr};
  auto* reply = g_dbus_connection_call_sync(bus, "org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop", "org.freedesktop.portal.Settings", "ReadAll", g_variant_new("(^as)", groups),
                                            G_VARIANT_TYPE("(a{sa{sv}})"), G_DBUS_CALL_FLAGS_NO_AUTO_START, 250, nullptr, nullptr);
  g_object_unref(bus);
  if (!reply) {
    return;
  }

  auto* values = g_variant_get_child_value(reply, 0);
  for (auto& entry : entries) {
    const auto key = std::string("org.kde.kdeglobals.") + entry.group;
    if (auto* section = g_variant_lookup_value(values, key.c_str(), G_VARIANT_TYPE_VARDICT)) {
      const char* value = nullptr;
      if (g_variant_lookup(section, entry.key, "&s", &value)) {
        entry.color = parseColor(value);
      }

      g_variant_unref(section);
    }
  }

  g_variant_unref(values);
  g_variant_unref(reply);
}
#endif

std::filesystem::path configDirectory() {
  std::filesystem::path directory;
  if (const char* config = std::getenv("XDG_CONFIG_HOME"); config && *config == '/') {
    directory = config;
  } else if (const char* home = std::getenv("HOME"); home && *home == '/') {
    directory = std::filesystem::path(home) / ".config";
  }

  return directory;
}

// Plasma exports the computed Breeze outline alongside its GTK palette.
// Only use a literal from the active scheme, without loading a GTK display.
std::optional<Color> exportedBorder(const std::filesystem::path& directory) {
  if (directory.empty()) {
    return {};
  }

  std::ifstream file(directory / "gtk-3.0/colors.css");
  std::string line;
  while (std::getline(file, line)) {
    auto text = trim(line);
    constexpr std::string_view key = "@define-color borders_breeze";
    if (!text.starts_with(key)) {
      continue;
    }

    text = trim(text.substr(key.size()));
    if (text.size() != 8 || text.front() != '#' || text.back() != ';') {
      continue;
    }

    unsigned rgb{};
    const auto last = text.data() + 7;
    const auto [end, error] = std::from_chars(text.data() + 1, last, rgb, 16);
    if (error == std::errc{} && end == last) {
      return Color::fromHex(rgb);
    }
  }

  return {};
}

void readConfig(auto& entries, const std::filesystem::path& directory) {
  if (directory.empty()) {
    return;
  }

  std::ifstream file(directory / "kdeglobals");
  std::string group;
  std::string line;
  while (std::getline(file, line)) {
    const auto text = trim(line);
    if (text.starts_with('[')) {
      group = text.ends_with(']') ? text.substr(1, text.size() - 2) : std::string_view{};
      continue;
    }

    const auto separator = text.find('=');
    if (separator == std::string_view::npos) {
      continue;
    }

    const auto key = trim(text.substr(0, separator));
    for (auto& entry : entries) {
      if (!entry.color && group == entry.group && key == entry.key) {
        entry.color = parseColor(text.substr(separator + 1));
      }
    }
  }
}
} // namespace

std::optional<Theme> PlasmaDesktop::palette(const Theme& fallback) const {
  std::array entries{Entry{"Colors:Window", "BackgroundNormal"},
                     Entry{"Colors:Window", "BackgroundAlternate"},
                     Entry{"Colors:Window", "ForegroundNormal"},
                     Entry{"Colors:Window", "ForegroundInactive"},
                     Entry{"Colors:Window", "ForegroundPositive"},
                     Entry{"Colors:Window", "ForegroundNeutral"},
                     Entry{"Colors:Window", "ForegroundNegative"},
                     Entry{"Colors:Button", "BackgroundNormal"},
                     Entry{"Colors:Button", "BackgroundAlternate"},
                     Entry{"Colors:Button", "ForegroundNormal"},
                     Entry{"Colors:Button", "DecorationHover"},
                     Entry{"Colors:Button", "DecorationFocus"},
                     Entry{"Colors:View", "BackgroundNormal"},
                     Entry{"Colors:View", "BackgroundAlternate"},
                     Entry{"Colors:View", "ForegroundNormal"},
                     Entry{"Colors:Selection", "BackgroundNormal"},
                     Entry{"Colors:Selection", "ForegroundNormal"},
                     Entry{"Colors:Selection", "DecorationHover"},
                     Entry{"Colors:Header", "BackgroundNormal"},
                     Entry{"Colors:Header", "ForegroundNormal"},
                     Entry{"WM", "activeFrame"},
                     Entry{"WM", "activeBackground"},
                     Entry{"WM", "activeForeground"}};
#if defined(GLACIER_HAVE_GIO)
  readPortal(entries);
#endif
  const auto available = [](const Entry& entry) {
    return entry.color.has_value();
  };

  const auto directory = configDirectory();
  if (!std::ranges::all_of(entries, available)) {
    readConfig(entries, directory);
  }

  if (std::ranges::none_of(entries, available)) {
    return {};
  }

  const auto& [window, alternate, foreground, inactive, positive, neutral, negative, button, pressed, buttonText, hover, focus, view, alternateView, viewText, selection, selectedText, accentHover,
               header, headerText, frame, title, titleText] = entries;
  const auto background = window.color.value_or(fallback.palette.windowBg);
  const auto defaults = util::colorRelativeLuminance(background) > .4f ? Theme::light().palette : Theme::dark().palette;
  auto theme = fromColors(background, button.color.value_or(defaults.surface), view.color.value_or(defaults.base), foreground.color.value_or(defaults.textPrimary),
                          selection.color.value_or(fallback.palette.accent), selectedText.color.value_or(selection.color ? defaults.accentText : fallback.palette.accentText));
  auto& palette = theme.palette;
  palette.border = frame.color
                       .or_else([&] {
                         return exportedBorder(directory);
                       })
                       .value_or(alternate.color.value_or(palette.border));
  palette.buttonText = buttonText.color;
  palette.viewText = viewText.color;
  palette.alternateBase = alternateView.color;
  palette.hoverBorder = hover.color;
  palette.focusBorder = focus.color;
  palette.titleBar = header.color ? header.color : title.color;
  palette.titleText = headerText.color ? headerText.color : titleText.color;
  palette.accentHover = accentHover.color.value_or(palette.accentHover);
  if (hover.color) {
    palette.surfaceHover = util::colorLerp(palette.surface, *hover.color, .18f);
  }

  palette.surfaceActive = pressed.color.value_or(palette.surfaceActive);
  palette.textSecondary = inactive.color.value_or(palette.textSecondary);
  palette.textDisabled = inactive.color.value_or(palette.textDisabled);
  palette.success = positive.color.value_or(defaults.success);
  palette.warning = neutral.color.value_or(defaults.warning);
  palette.danger = negative.color.value_or(defaults.danger);
  return theme;
}
} // namespace glacier::platform
