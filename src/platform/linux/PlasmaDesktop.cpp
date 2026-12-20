#include "Freedesktop.hpp"
#include <cstdio>
#if defined(GLACIER_HAVE_GIO)
#include <gio/gio.h>
#endif

namespace glacier::platform {
std::optional<Theme> PlasmaDesktop::palette(const Theme& fallback) const {
#if defined(GLACIER_HAVE_GIO)
  if (!g_getenv("DBUS_SESSION_BUS_ADDRESS")) {
    return {};
  }
  auto* bus = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, nullptr);
  if (!bus) {
    return {};
  }
  const char* groups[] = {"org.kde.kdeglobals.Colors:*", nullptr};
  auto* reply = g_dbus_connection_call_sync(bus, "org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop", "org.freedesktop.portal.Settings", "ReadAll", g_variant_new("(^as)", groups),
                                            G_VARIANT_TYPE("(a{sa{sv}})"), G_DBUS_CALL_FLAGS_NO_AUTO_START, 250, nullptr, nullptr);
  g_object_unref(bus);
  if (!reply) {
    return {};
  }
  auto* values = g_variant_get_child_value(reply, 0);
  const auto color = [&](const char* group, const char* name, Color initial) {
    const auto key = std::string("org.kde.kdeglobals.Colors:") + group;
    auto* section = g_variant_lookup_value(values, key.c_str(), G_VARIANT_TYPE_VARDICT);
    if (!section) {
      return initial;
    }
    const char* value = nullptr;
    unsigned r, g, b;
    if (g_variant_lookup(section, name, "&s", &value) && std::sscanf(value, "%u,%u,%u", &r, &g, &b) == 3 && r <= 255 && g <= 255 && b <= 255) {
      initial = Color::fromHex((r << 16) | (g << 8) | b);
    }
    g_variant_unref(section);
    return initial;
  };
  const auto& p = fallback.palette;
  auto theme = fromColors(color("Window", "BackgroundNormal", p.windowBg), color("Button", "BackgroundNormal", p.surface), color("View", "BackgroundNormal", p.base),
                          color("Window", "ForegroundNormal", p.textPrimary), color("Selection", "BackgroundNormal", p.accent), color("Selection", "ForegroundNormal", p.accentText));
  theme.palette.textDisabled = color("Window", "ForegroundInactive", theme.palette.textDisabled);
  theme.palette.success = color("Window", "ForegroundPositive", p.success);
  theme.palette.warning = color("Window", "ForegroundNeutral", p.warning);
  theme.palette.danger = color("Window", "ForegroundNegative", p.danger);
  const bool found = g_variant_n_children(values) > 0;
  g_variant_unref(values);
  g_variant_unref(reply);
  if (found) {
    return theme;
  }
#else
  (void)fallback;
#endif
  return {};
}
} // namespace glacier::platform
