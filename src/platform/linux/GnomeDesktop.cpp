#include "Freedesktop.hpp"
#if defined(GLACIER_HAVE_GIO)
#include <gio/gio.h>
#endif

namespace glacier::platform {
void GnomeDesktop::completeAppearance(Appearance& appearance) const {
#if defined(GLACIER_HAVE_GIO)
  if (appearance.dark) {
    return;
  }

  auto* source = g_settings_schema_source_get_default();
  auto* schema = source ? g_settings_schema_source_lookup(source, "org.gnome.desktop.interface", true) : nullptr;
  if (!schema) {
    return;
  }

  if (g_settings_schema_has_key(schema, "color-scheme")) {
    auto* settings = g_settings_new_full(schema, nullptr, nullptr);
    auto* scheme = g_settings_get_string(settings, "color-scheme");
    if (g_strcmp0(scheme, "prefer-dark") == 0) {
      appearance.dark = true;
    }

    if (g_strcmp0(scheme, "prefer-light") == 0) {
      appearance.dark = false;
    }

    g_free(scheme);
    g_object_unref(settings);
  }

  g_settings_schema_unref(schema);
#else
  (void)appearance;
#endif
}
} // namespace glacier::platform
