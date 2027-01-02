#include "glacier/core/Theme.hpp"
#include "glacier/core/StyleSheet.hpp"
#include "glacier/core/Types.hpp"

namespace glacier {

Theme Theme::glacier() noexcept {
  Theme theme{};
  theme.palette = Palette{
      .windowBg = Color::fromHex(0x202B36),
      .surface = Color::fromHex(0x303F4E),
      .surfaceHover = Color::fromHex(0x394F61),
      .surfaceActive = Color::fromHex(0x214C64),
      .border = Color::fromHex(0x657F91),
      .textPrimary = Color::fromHex(0xEAF4FB),
      .textSecondary = Color::fromHex(0xB5C9D8),
      .textDisabled = Color::fromHex(0x879EAE),
      .accent = Color::fromHex(0x62D4F2),
      .accentHover = Color::fromHex(0xA2EAFF),
      .accentText = Color::fromHex(0x0D2734),
      .success = Color::fromHex(0x53D9BB),
      .warning = Color::fromHex(0xF1C777),
      .danger = Color::fromHex(0xFA8787),
      .base = Color::fromHex(0x15212D),
  };

  static const StyleSheet skDefaults = [] {
    StyleSheet sheet;
    sheet.parse(R"css(
      PushButton {
        background: #145876;
        color: white;
        border: 1px solid #82daff;
        border-radius: 9px;
      }

      PushButton:checked {
        background: #a2eaff;
        color: #0d2734;
      }

      PushButton:hover {
        background: #197499;
      }

      PushButton:checked:hover {
        background: #c7f3ff;
      }

      PushButton:pressed,
      PushButton:checked:pressed {
        background: #62d4f2;
        color: #0d2734;
      }

      PushButton:disabled {
        background: #303f4e;
        color: #879eae;
        border-color: #657F91;
      }
    )css");
    return sheet;
  }();
  theme.styleSheet = skDefaults;
  return theme;
}

Theme Theme::dark() noexcept {
  return glacier();
}

Theme Theme::light() noexcept {
  Theme theme{};
  theme.palette = Palette{
      .windowBg = Color::fromHex(0xE7EEF4),
      .surface = Color::fromHex(0xF5F9FC),
      .surfaceHover = Color::fromHex(0xE1F2FA),
      .surfaceActive = Color::fromHex(0xC0E5F6),
      .border = Color::fromHex(0x6C879A),
      .textPrimary = Color::fromHex(0x142C3D),
      .textSecondary = Color::fromHex(0x405C70),
      .textDisabled = Color::fromHex(0x697F90),
      .accent = Color::fromHex(0x00688D),
      .accentHover = Color::fromHex(0x005878),
      .accentText = Color::fromHex(0xF8FCFF),
      .success = Color::fromHex(0x087560),
      .warning = Color::fromHex(0x895C0D),
      .danger = Color::fromHex(0xB73040),
      .base = Color::fromHex(0xFBFDFF),
  };

  theme.metrics.shadowOpacity = 0.12F;
  return theme;
}

} // namespace glacier
