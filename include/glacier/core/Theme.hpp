#pragma once

#include "glacier/core/StyleSheet.hpp"
#include "glacier/core/Types.hpp"
#include <optional>

namespace glacier {

struct Palette {
  Color windowBg;
  Color surface;
  Color surfaceHover;
  Color surfaceActive;
  Color border;
  Color textPrimary;
  Color textSecondary;
  Color textDisabled;
  Color accent;
  Color accentHover;
  Color accentText;
  Color success;
  Color warning;
  Color danger;
  Color base = windowBg;
  std::optional<Color> buttonText{};
  std::optional<Color> viewText{};
  std::optional<Color> hoverBorder{};
  std::optional<Color> focusBorder{};
  std::optional<Color> alternateBase{};
  std::optional<Color> titleBar{};
  std::optional<Color> titleText{};
  bool systemColors{};
};

struct StyleMetrics {
  float windowPadding = 12.0f;
  float framePaddingX = 8.0f;
  float framePaddingY = 6.0f;
  float itemSpacingX = 8.0f;
  float itemSpacingY = 6.0f;
  float cornerRadius = 7.0f;
  float borderWidth = 1.0f;
  float fontSize = 15.0f;
  float controlHeight = 28.0f;
  bool enableDropShadows = true;
  float shadowOffsetX = 0.0f;
  float shadowOffsetY = 2.0f;
  float shadowBlur = 6.0f;
  float shadowOpacity = 0.22f;
  bool autoTextContrast = true;
  float transitionMs = 90.f;
  float headerGradientStrength = 1.f;
};

struct Theme {
  Palette palette;
  StyleMetrics metrics;
  StyleSheet styleSheet;

  bool setStyleSheet(std::string_view source) {
    return styleSheet.parse(source);
  }

  // Default GlacierUI theme: deep arctic slate with crisp ice-cyan accents.
  static Theme glacier() noexcept;

  static Theme defaultTheme() noexcept {
    return glacier();
  }

  // Polar dark preset (alias of glacier() for explicit light/dark switching).
  static Theme dark() noexcept;

  // Snowfield light preset: cool frosted surfaces with deep fjord slate ink.
  static Theme light() noexcept;

  // Snapshot the desktop palette on the UI thread. The default stays Glacier.
  static Theme system();
};

} // namespace glacier
