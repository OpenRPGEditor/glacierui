#include "glacier/Glacier.hpp"

int main() {
  for (const auto* path : {":/test/gallery/icons/reset.svg", ":/test/gallery/icons/ok.svg", ":/test/gallery/source/shaders/ui.vert", ":/test/float.svg", ":/test/tools/reset.svg"}) {
    if (!glacier::Resource::exists(path)) {
      return 10;
    }
  }

  for (const auto* path : {":/test/gallery/icons/excluded.svg", ":/test/unused/reset.svg", ":/test/unused/apply.svg", ":/test/missing.ui.json"}) {
    if (glacier::Resource::exists(path)) {
      return 11;
    }
  }

  for (const auto* path : {":/test/tools/glacier.svg", ":/test/tools/designer/glacier.png"}) {
    if (glacier::Resource::exists(path) != bool(GLACIER_TEST_DEBUG)) {
      return 12;
    }
  }

  if (glacier::Resource::mount({}) || glacier::Resource::read(":/missing") || !glacier::Resource::exists(":/direct/apply.png")) {
    return 6;
  }

  if (glacier::Resource::children(":/assets") != std::vector<std::string>{"fonts", "icons", "shaders"}) {
    return 1;
  }

  if (glacier::Resource::read(":/missing")) {
    return 2;
  }

  if (glacier::Image::loadPNG(":/assets/icons/apply.png").isNull()) {
    return 3;
  }
#if GLACIER_HAVE_SVG
  const auto svg = glacier::Image::loadSVG(":/assets/icons/glacier.svg");
  if (!svg.isScalable()) {
    return 4;
  }

  const auto hot = svg.rasterized(16, 16);
  const auto held = svg.rasterized(24, 24);
  for (unsigned size : {32u, 48u, 16u, 64u}) {
    if (svg.rasterized(size, size).isNull()) {
      return 13;
    }
  }

  if (!hot.isShared() || held.isShared()) {
    return 14;
  }

  const auto restored = svg.withFilter(glacier::render::TextureFilter::Nearest).rasterized(24, 24);
  if (restored != held.withFilter(glacier::render::TextureFilter::Nearest) || !held.isShared()) {
    return 15;
  }
#endif
  glacier::FontManager fonts;
  auto font = fonts.defaultFont();
  font.family = "Embedded";
  font.assetPath = ":/assets/fonts/NotoSans-Regular.ttf";
  if (!fonts.registerFont(font) || !fonts.setDefaultFont(font) || !fonts.shape("Glacier").usedHarfBuzz) {
    return 5;
  }
}
