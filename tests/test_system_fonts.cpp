#include "glacier/core/Font.hpp"
#include <cstdio>

int main() {
  glacier::FontManager manager;
  auto bundled = manager.shape("ffi");
  if (!bundled.usedHarfBuzz || bundled.glyphs.size() >= 3) {
    return 1;
  }

  const auto fonts = manager.systemFonts();
  // Exercise system registration independently of the bundled fallback.
  for (const auto& font : fonts) {
    if (font.family != "Noto Sans Sinhala" || !font.regularStyle || font.italic || font.weight != glacier::FontWeight::Regular) {
      continue;
    }

    const auto latin = manager.shape("A");
    const auto* resolved = manager.findFont(font.family);
    if (!resolved || resolved->assetPath != font.assetPath) {
      return 3;
    }

    glacier::FontManager order;
    auto game = *resolved;
    game.family = "Project";
    if (!order.setFallbackFamilies({}) || !order.registerFont(game)) {
      return 6;
    }

    const auto installed = order.shape("ක").glyphs.front();
    if (!installed.glyphId || order.rasterize(installed, order.defaultFont()).coverage.empty()) {
      return 7;
    }

    if (!order.setFallbackFamilies({"Project"})) {
      return 8;
    }

    const auto preferred = order.shape("ක").glyphs.front();
    if (preferred.faceId == installed.faceId || preferred.faceId != order.shape("ක", game).glyphs.front().faceId) {
      return 9;
    }

    if (!order.removeFamily("Project") || order.shape("ක").glyphs.front().faceId != installed.faceId) {
      return 10;
    }

    const auto run = manager.shape("Aශ්‍රීලංකාව");
    if (!run.usedHarfBuzz || run.glyphs.size() < 2 || run.glyphs.front().faceId != latin.glyphs.front().faceId) {
      return 4;
    }

    for (const auto& glyph : run.glyphs) {
      if (!glyph.glyphId || (glyph.cluster > 0 && glyph.faceId == latin.glyphs.front().faceId)) {
        return 5;
      }
    }

    printf("Sinhala system fallback: %s\n", resolved->assetPath.c_str());
    break;
  }

  for (auto& font : fonts) {
    if (font.italic || font.weight != glacier::FontWeight::Regular || manager.findFont(font.family)) {
      continue;
    }

    if (!manager.registerFont(font) || !manager.setDefaultFont(font)) {
      continue;
    }

    auto run = manager.shape("Glacier");
    if (!run.usedHarfBuzz || run.glyphs.empty() || !run.glyphs.front().glyphId) {
      continue;
    }

    auto bitmap = manager.rasterize(run.glyphs.front(), font);
    if (bitmap.coverage.empty()) {
      continue;
    }

    printf("%zu system faces, %s, %zu shaped glyphs, %ux%u bitmap\n", fonts.size(), font.family.c_str(), run.glyphs.size(), bitmap.width, bitmap.height);
    return 0;
  }

  return fonts.empty() ? 77 : 2;
}
