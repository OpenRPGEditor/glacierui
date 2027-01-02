#include "../Desktop.hpp"
#include <format>
#include <windows.h>

#include <uxtheme.h>
#include <vssym32.h>

namespace glacier::platform {
namespace {
// Use the visual style for each control when available. Widget-local rules
// still take precedence over these application-wide defaults.
void appendBorders(std::string& rules, const wchar_t* name, int part, std::string_view widget, int normal, int hot, int focused, int disabled) {
  auto handle = OpenThemeData(nullptr, name);
  if (!handle) {
    return;
  }

  const auto append = [&](int state, std::string_view pseudo) {
    COLORREF rgb{};
    if (SUCCEEDED(GetThemeColor(handle, part, state, TMT_BORDERCOLOR, &rgb))) {
      rules += std::format("{}{} {{ border-color: #{:02x}{:02x}{:02x}; }}\n", widget, pseudo, GetRValue(rgb), GetGValue(rgb), GetBValue(rgb));
    }
  };

  append(normal, "");
  append(hot, ":hover");
  append(focused, ":focus");
  append(disabled, ":disabled");
  CloseThemeData(handle);
}

class WindowsDesktop final : public Desktop {
public:
  DialogButtonMetrics dialogButtons() const override {
    HDC screen = GetDC(nullptr);
    const auto dpi = screen ? GetDeviceCaps(screen, LOGPIXELSX) : 96;
    if (screen) {
      ReleaseDC(nullptr, screen);
    }

    DialogButtonMetrics result;
    const auto units = GetDialogBaseUnits();
    if (units && dpi > 0) {
      result.width = 50.f * LOWORD(units) * 96 / (4 * dpi);
      result.height = 14.f * HIWORD(units) * 96 / (8 * dpi);
      result.spacing = 4.f * LOWORD(units) * 96 / (4 * dpi);
    }

    return result;
  }

  Theme theme() const override {
    const auto color = [](int index) {
      const auto rgb = GetSysColor(index);
      return Color::rgba(GetRValue(rgb) / 255.f, GetGValue(rgb) / 255.f, GetBValue(rgb) / 255.f);
    };

    auto theme = fromColors(color(COLOR_3DFACE), color(COLOR_BTNFACE), color(COLOR_WINDOW), color(COLOR_WINDOWTEXT), color(COLOR_HIGHLIGHT), color(COLOR_HIGHLIGHTTEXT));
    theme.palette.textDisabled = color(COLOR_GRAYTEXT);
    theme.palette.border = color(COLOR_3DSHADOW);
    theme.palette.buttonText = color(COLOR_BTNTEXT);
    theme.palette.viewText = color(COLOR_WINDOWTEXT);
    theme.palette.titleBar = color(COLOR_ACTIVECAPTION);
    theme.palette.titleText = color(COLOR_CAPTIONTEXT);
    theme.palette.focusBorder = color(COLOR_HIGHLIGHT);
    theme.palette.hoverBorder = color(COLOR_HOTLIGHT);
    theme.palette.surfaceActive = color(COLOR_3DLIGHT);
    theme.palette.surfaceHover = color(COLOR_BTNHIGHLIGHT);
    theme.palette.accentHover = color(COLOR_HOTLIGHT);
    theme.palette.textSecondary = color(COLOR_WINDOWTEXT);
    HIGHCONTRASTW contrast{sizeof(HIGHCONTRASTW)};
    if (IsAppThemed() && SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) && !(contrast.dwFlags & HCF_HIGHCONTRASTON)) {
      std::string rules;
      appendBorders(rules, L"Edit", EP_EDITBORDER_NOSCROLL, "LineEdit", EPSN_NORMAL, EPSN_HOT, EPSN_FOCUSED, EPSN_DISABLED);
      appendBorders(rules, L"Button", BP_PUSHBUTTON, "PushButton", PBS_NORMAL, PBS_HOT, PBS_DEFAULTED, PBS_DISABLED);
      appendBorders(rules, L"ComboBox", CP_BORDER, "ComboBox", CBB_NORMAL, CBB_HOT, CBB_FOCUSED, CBB_DISABLED);
      if (!rules.empty()) {
        theme.setStyleSheet(rules);
      }
    }

    return theme;
  }
};
} // namespace

const Desktop& Desktop::current() {
  static const WindowsDesktop skDesktop;
  return skDesktop;
}
} // namespace glacier::platform
