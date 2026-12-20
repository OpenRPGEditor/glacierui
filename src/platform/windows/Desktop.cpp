#include "../Desktop.hpp"
#include <windows.h>

namespace glacier::platform {
namespace {
class WindowsDesktop final : public Desktop {
public:
  DialogButtonMetrics dialogButtons() const override {
    DialogButtonMetrics result;
    const auto units = GetDialogBaseUnits();
    HDC screen = GetDC(nullptr);
    const auto dpi = screen ? GetDeviceCaps(screen, LOGPIXELSX) : 96;
    if (screen) {
      ReleaseDC(nullptr, screen);
    }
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
    return theme;
  }
};
} // namespace

const Desktop& Desktop::current() {
  static const WindowsDesktop desktop;
  return desktop;
}
} // namespace glacier::platform
