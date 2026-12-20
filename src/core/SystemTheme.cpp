#include "../platform/Desktop.hpp"
#include "glacier/util/Utilities.hpp"

namespace glacier {
Theme Theme::system() {
  auto theme = platform::Desktop::current().theme();
  theme.palette.systemColors = true;
  theme.metrics.headerGradientStrength = 0;
  theme.metrics.autoTextContrast = false;
  return theme;
}

Theme platform::Desktop::fromColors(Color window, Color button, Color base, Color text, Color highlight, Color highlightedText) {
  auto theme = util::colorRelativeLuminance(window) > .4f ? Theme::light() : Theme::dark();
  theme.styleSheet = {};
  auto& p = theme.palette;
  p.windowBg = window;
  p.surface = button;
  p.base = base;
  p.textPrimary = text;
  p.textSecondary = util::colorLerp(text, window, .25f);
  p.textDisabled = util::colorLerp(text, window, .5f);
  p.accent = highlight;
  p.accentText = highlightedText;
  p.accentHover = util::colorLerp(highlight, text, .2f);
  p.surfaceHover = util::colorLerp(button, highlight, .18f);
  p.surfaceActive = util::colorLerp(base, highlight, .4f);
  p.border = util::colorLerp(window, text, .35f);
  return theme;
}

} // namespace glacier
