#include "../Desktop.hpp"
#import <AppKit/AppKit.h>
namespace glacier::platform {
namespace {
class MacDesktop final : public Desktop {
public:
  DialogButtonMetrics dialogButtons() const override {
    DialogButtonMetrics result;
    result.order = {DialogRole::Apply, DialogRole::Reject, DialogRole::Accept};
    result.alignment = DialogAlignment::Split;
    @autoreleasepool {
      NSButton *button = [NSButton buttonWithTitle:@"Cancel" target:nil action:nil];
      const auto size = button.fittingSize;
      if (size.width > 0 && size.height > 0) {
        result.width = size.width;
        result.height = size.height;
      }
    }

    return result;
  }

  Theme theme() const override {
    @autoreleasepool {
      const auto color = [](NSColor *value) {
        NSColor *rgb = [value colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
        return Color::rgba(static_cast<float>(rgb.redComponent), static_cast<float>(rgb.greenComponent), static_cast<float>(rgb.blueComponent), static_cast<float>(rgb.alphaComponent));
      };

      auto theme = fromColors(color(NSColor.windowBackgroundColor), color(NSColor.controlColor), color(NSColor.textBackgroundColor), color(NSColor.labelColor),
                              color(NSColor.selectedContentBackgroundColor), color(NSColor.alternateSelectedControlTextColor));
      auto &p = theme.palette;
      p.border = color(NSColor.separatorColor);
      p.buttonText = color(NSColor.controlTextColor);
      p.viewText = color(NSColor.textColor);
      p.textSecondary = color(NSColor.secondaryLabelColor);
      p.textDisabled = color(NSColor.disabledControlTextColor);
      p.surfaceHover = color(NSColor.unemphasizedSelectedContentBackgroundColor);
      p.surfaceActive = color(NSColor.selectedControlColor);
      p.hoverBorder = color(NSColor.controlAccentColor);
      p.focusBorder = color(NSColor.keyboardFocusIndicatorColor);
      p.accentHover = color(NSColor.controlAccentColor);
      p.titleBar = color(NSColor.windowBackgroundColor);
      p.titleText = color(NSColor.windowFrameTextColor);
      auto *rows = NSColor.alternatingContentBackgroundColors;
      if (rows.count > 1)
        p.alternateBase = color(rows[1]);
      p.success = color(NSColor.systemGreenColor);
      p.warning = color(NSColor.systemOrangeColor);
      p.danger = color(NSColor.systemRedColor);
      return theme;
    }
  }
};
} // namespace

const Desktop &Desktop::current() {
  static const MacDesktop skDesktop;
  return skDesktop;
}
} // namespace glacier::platform
