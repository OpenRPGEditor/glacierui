#include "Freedesktop.hpp"
#include "glacier/util/Utilities.hpp"
#include <cstdlib>
#include <ranges>
#if GLACIER_WITH_SDL3
#include <SDL3/SDL_video.h>
#endif
#if defined(GLACIER_HAVE_GIO)
#include <gio/gio.h>
#endif
#if defined(GLACIER_HAVE_GTK3)
#include <gtk/gtk.h>
#endif

namespace glacier::platform {
DialogButtonMetrics Freedesktop::dialogButtons() const {
  DialogButtonMetrics result;
#if defined(GLACIER_HAVE_GTK3)
  if (gtk_init_check(nullptr, nullptr)) {
    auto* dialog = gtk_dialog_new();
    auto* button = gtk_dialog_add_button(GTK_DIALOG(dialog), "Cancel", GTK_RESPONSE_CANCEL);
    gtk_widget_show(button);
    GtkRequisition natural{};
    gtk_widget_get_preferred_size(button, nullptr, &natural);
    if (natural.width > 0 && natural.height > 0) {
      result.width = natural.width;
      result.height = natural.height;
    }

    auto* parent = gtk_widget_get_parent(button);
    if (GTK_IS_BOX(parent)) {
      result.spacing = gtk_box_get_spacing(GTK_BOX(parent));
    }

    gtk_widget_destroy(dialog);
  }
#endif
  return result;
}

DialogButtonMetrics GnomeDesktop::dialogButtons() const {
  auto result = Freedesktop::dialogButtons();
#if defined(GLACIER_HAVE_GTK3)
  if (auto* settings = gtk_settings_get_default()) {
    gboolean alternative = false;
    g_object_get(settings, "gtk-alternative-button-order", &alternative, nullptr);
    if (alternative) {
      return result;
    }
  }
#endif
  result.order = {DialogRole::Apply, DialogRole::Reject, DialogRole::Accept};
  return result;
}

DialogButtonMetrics PlasmaDesktop::dialogButtons() const {
  auto result = Freedesktop::dialogButtons();
  result.order = {DialogRole::Accept, DialogRole::Apply, DialogRole::Reject};
  return result;
}

const Desktop& Desktop::current() {
  static const Freedesktop skGeneric;
  static const GnomeDesktop skGnome;
  static const PlasmaDesktop skPlasma;
  const char* session = std::getenv("XDG_CURRENT_DESKTOP");
  if (!session || !*session) {
    return skGeneric;
  }

  for (auto token : std::string_view(session) | std::views::split(':')) {
    const std::string_view name(token.begin(), token.end());
    if (name == "GNOME") {
      return skGnome;
    }

    if (name == "KDE") {
      return skPlasma;
    }
  }

  return skGeneric;
}

Freedesktop::Appearance Freedesktop::portalAppearance() {
  Appearance result;
#if defined(GLACIER_HAVE_GIO)
  if (!std::getenv("DBUS_SESSION_BUS_ADDRESS")) {
    return result;
  }

  auto* bus = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, nullptr);
  if (!bus) {
    return result;
  }

  const char* namespaces[] = {"org.freedesktop.appearance", nullptr};
  auto* reply = g_dbus_connection_call_sync(bus, "org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop", "org.freedesktop.portal.Settings", "ReadAll", g_variant_new("(^as)", namespaces),
                                            G_VARIANT_TYPE("(a{sa{sv}})"), G_DBUS_CALL_FLAGS_NO_AUTO_START, 250, nullptr, nullptr);
  g_object_unref(bus);
  if (!reply) {
    return result;
  }

  auto* groups = g_variant_get_child_value(reply, 0);
  if (auto* settings = g_variant_lookup_value(groups, namespaces[0], G_VARIANT_TYPE_VARDICT)) {
    guint32 scheme = 0;
    if (g_variant_lookup(settings, "color-scheme", "u", &scheme) && (scheme == 1 || scheme == 2)) {
      result.dark = scheme == 1;
    }

    double r;
    double g;
    double b;
    if (g_variant_lookup(settings, "accent-color", "(ddd)", &r, &g, &b) && r >= 0 && r <= 1 && g >= 0 && g <= 1 && b >= 0 && b <= 1) {
      result.accent = Color::rgba(float(r), float(g), float(b));
    }

    g_variant_unref(settings);
  }

  g_variant_unref(groups);
  g_variant_unref(reply);
#endif
  return result;
}

std::optional<Theme> Freedesktop::palette(const Theme& fallback) const {
#if defined(GLACIER_HAVE_GTK3)
  if (gtk_init_check(nullptr, nullptr)) {
    auto* context = gtk_style_context_new();
    auto* path = gtk_widget_path_new();
    gtk_widget_path_append_type(path, GTK_TYPE_WINDOW);
    gtk_style_context_set_path(context, path);
    gtk_widget_path_unref(path);
    const auto color = [](const GdkRGBA& rgba) {
      return Color::rgba(static_cast<float>(rgba.red), static_cast<float>(rgba.green), static_cast<float>(rgba.blue), static_cast<float>(rgba.alpha));
    };

    const auto lookup = [&](const char* name, Color fallback) {
      GdkRGBA rgba{};
      return gtk_style_context_lookup_color(context, name, &rgba) ? color(rgba) : fallback;
    };

    const auto bg = lookup("theme_bg_color", fallback.palette.windowBg);
    const auto defaults = util::colorRelativeLuminance(bg) > .4f ? Theme::light().palette : Theme::dark().palette;

    // Resolve the actual button states even when the theme has no named
    // hover or active color. Gradient-only themes can return transparent.
    auto* button = gtk_button_new();
    g_object_ref_sink(button);
    auto* style = gtk_widget_get_style_context(button);
    const auto stateColor = [&](GtkStateFlags state, const char* property, Color fallback) {
      GdkRGBA* rgba = nullptr;
      gtk_style_context_get(style, state, property, &rgba, nullptr);
      if (!rgba) {
        return fallback;
      }

      const auto value = rgba->alpha > 0 ? color(*rgba) : fallback;
      gdk_rgba_free(rgba);
      return value;
    };

    const auto text = lookup("theme_fg_color", defaults.textPrimary);
    auto result = fromColors(bg, stateColor(GTK_STATE_FLAG_NORMAL, "background-color", bg), lookup("theme_base_color", defaults.base), text, lookup("theme_selected_bg_color", fallback.palette.accent),
                             lookup("theme_selected_fg_color", defaults.accentText));
    auto& p = result.palette;
    p.border = lookup("borders", stateColor(GTK_STATE_FLAG_NORMAL, "border-color", p.border));
    p.buttonText = stateColor(GTK_STATE_FLAG_NORMAL, "color", text);
    p.viewText = lookup("theme_text_color", text);
    p.textSecondary = lookup("dim_label_color", lookup("theme_unfocused_fg_color", p.textSecondary));
    p.textDisabled = lookup("insensitive_fg_color", stateColor(GTK_STATE_FLAG_INSENSITIVE, "color", p.textDisabled));
    p.surfaceHover = stateColor(GTK_STATE_FLAG_PRELIGHT, "background-color", p.surfaceHover);
    p.surfaceActive = stateColor(GTK_STATE_FLAG_ACTIVE, "background-color", p.surfaceActive);
    p.hoverBorder = stateColor(GTK_STATE_FLAG_PRELIGHT, "border-color", p.accentHover);
    p.focusBorder = stateColor(GTK_STATE_FLAG_FOCUSED, "border-color", p.accent);
    p.titleBar = lookup("headerbar_bg_color", lookup("theme_header_background_breeze", bg));
    p.titleText = lookup("headerbar_fg_color", lookup("theme_header_foreground_breeze", text));
    p.alternateBase = lookup("theme_base_color_alt", p.base);
    p.success = lookup("success_color", p.success);
    p.warning = lookup("warning_color", p.warning);
    p.danger = lookup("error_color", p.danger);
    gtk_style_context_add_class(style, GTK_STYLE_CLASS_SUGGESTED_ACTION);
    p.accentHover = stateColor(GTK_STATE_FLAG_PRELIGHT, "background-color", p.accentHover);
    g_object_unref(button);
    g_object_unref(context);

    return result;
  }
#else
  (void)fallback;
#endif
  return {};
}

Theme Freedesktop::theme() const {
  auto appearance = portalAppearance();
  completeAppearance(appearance);
  bool preferDark = true;
#if GLACIER_WITH_SDL3
  preferDark = SDL_GetSystemTheme() != SDL_SYSTEM_THEME_LIGHT;
#endif
  auto theme = appearance.dark.value_or(preferDark) ? Theme::dark() : Theme::light();
  theme.styleSheet = {};

  if (appearance.accent) {
    auto& p = theme.palette;
    p.accent = *appearance.accent;
    p.accentHover = util::colorLerp(p.accent, p.textPrimary, .2f);
    p.surfaceHover = util::colorLerp(p.surface, p.accent, .18f);
    p.surfaceActive = util::colorLerp(p.base, p.accent, .4f);
    const auto white = Color::fromHex(0xffffff);
    const auto black = Color::fromHex(0);
    p.accentText = util::colorContrastRatio(white, p.accent) > util::colorContrastRatio(black, p.accent) ? white : black;
  }

  // Portal appearance supplies defaults when a desktop role is unavailable.
  // A complete native scheme also supplies its own selected text and states.
  return palette(theme).value_or(theme);
}
} // namespace glacier::platform
