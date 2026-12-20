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
        return Color::rgba(static_cast<float>(rgb.redComponent), static_cast<float>(rgb.greenComponent), static_cast<float>(rgb.blueComponent));
      };
      return fromColors(color(NSColor.windowBackgroundColor), color(NSColor.controlColor), color(NSColor.textBackgroundColor), color(NSColor.labelColor), color(NSColor.selectedContentBackgroundColor),
                        color(NSColor.alternateSelectedControlTextColor));
    }
  }
};
} // namespace
const Desktop &Desktop::current() {
  static const MacDesktop desktop;
  return desktop;
}
} // namespace glacier::platform
