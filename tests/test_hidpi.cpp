#include "glacier/Glacier.hpp"
#include "TestSupport.hpp"

#include <array>
#include <charconv>
#include <cstdlib>
#include <iostream>
#include <limits>

using namespace glacier;
using namespace glacier::render;

namespace {
void checkNativePopup(Renderer& renderer) {
  ComboBox combo;
  combo.setItems({"First", "Second"});
  combo.setGeometry({32, 24, 190, 28});
  combo.showPopup(renderer);
  if (!combo.popupWindow()) {
    CHECK(combo.isPopupVisible());
    CHECK(!renderer.device().diagnostics().hasErrors());
    return;
  }
  const auto theme = Theme::defaultTheme();
  for (int frame = 0; frame < 2; ++frame) {
    renderer.beginFrame(theme);
    renderer.drawRectFilled({0, 0, 220, 160}, Color::fromHex(0xff00ff));
    const auto count = renderer.drawList().vertices.size();
    combo.renderPopup(renderer, theme);
    CHECK(renderer.recordingWindow() == &renderer.window() && renderer.drawList().vertices.size() == count);
    if (frame == 1) {
      combo.hidePopup();
    }
    renderer.endFrame();
    CHECK(!renderer.recordingWindow());
  }
}

void checkWaylandPlacement(Renderer& renderer) {
  using namespace glacier::dock;
  WindowManager windows(renderer.device());
  DockManager manager(&windows);
  DockWidget panel("Maps");
  DockWidget target("Events");
  manager.addDockWidget(&target, DockArea::Left);
  manager.addDockWidget(&panel, DockArea::Right);
  const auto& metrics = renderer.window().displayMetrics();
  manager.layout({0, 0, metrics.logicalViewportWidth(), metrics.logicalViewportHeight()});
  manager.floatDockWidget(&panel, {140, 150, 300, 200});
  CHECK(manager.hasNativeFloatingWindow(&panel));
  auto send = [&](InputEventType type, Vec2 point, DockWidget* source) { CHECK(manager.handleEvent({.type = type, .x = point.x, .y = point.y, .button = 1}, source)); };
  const Vec2 center = util::rectCenter(target.geometry());
  send(InputEventType::MouseDown, {20, 10}, &panel);
  send(InputEventType::MouseMove, center, &panel);

  CHECK(panel.isFloating() && manager.dropPreview().width == 0);
  send(InputEventType::MouseMove, center, nullptr);
  CHECK(manager.dropPreview() == target.geometry());
  send(InputEventType::MouseUp, {40, 30}, &panel);
  CHECK(!panel.isFloating() && manager.isDockActive(&panel) && panel.geometry() == target.geometry());
  std::cout << "Wayland placement passed at density " << metrics.pixelDensity << std::endl;
}

void exercise(Renderer& renderer, RenderWindow& window, int frame, bool verify) {
  constexpr std::array modes{HiDpiMode::Auto, HiDpiMode::DisplayScaleOnly, HiDpiMode::PixelDensityOnly, HiDpiMode::PhysicalPixels};
  window.setHiDpiMode(modes[(frame / 12) % 4]);
  constexpr std::array scales{0.25f, 0.5f, 0.75f, 1.f, 1.25f, 1.5f, 1.75f, 2.f, 2.5f, 3.f, 4.f, 8.f};
  window.setUserScale(scales[frame % 12]);
  InputEvent ev;
  while (window.pollEvent(ev)) {
    CHECK(ev.type != InputEventType::Quit);
  }
  const auto dm = window.displayMetrics();
  const auto theme = frame % 2 ? Theme::light() : Theme::dark();
  renderer.beginFrame(window, theme);
  const float w = dm.logicalViewportWidth();
  const float h = dm.logicalViewportHeight();
  CHECK((renderer.currentClipRect() == Rect{0, 0, w, h}));
  renderer.drawRect({w * .05f, h * .05f, w * .9f, h * .9f}, theme.palette.base, theme.palette.border, 9.f, 1.f);
  renderer.pushClipRect({w * .1f, h * .1f, w * .8f, h * .55f});
  for (int i = 0; i < 6; ++i) {
    renderer.drawText({w * .12f, h * .1f + 24.f * static_cast<float>(i)}, "Glacier UI  •  سلام  •  こんにちは氷河  ffi", theme.palette.textPrimary);
  }
  renderer.popClipRect();
  renderer.drawRectFilled({0, 0, w * .04f, h * .04f}, Color::fromHex(0xFF00FF));
  renderer.drawHermite({w * .1f, h * .7f}, {w * .3f, -h * .3f}, {w * .9f, h * .7f}, {w * .3f, h * .3f}, theme.palette.accent, 2);
  renderer.pushClipRect({w * .75f, h * .75f, w * .125f, h * .125f});
  renderer.drawRectFilled({0, 0, w, h}, Color::fromHex(0xFF00FF));
  renderer.popClipRect();
  renderer.endFrame(window, false);
  const auto scale = dm.effectiveRenderScale();
  if (verify) {
    std::vector<std::uint8_t> pixels;
    unsigned pw = 0;
    unsigned ph = 0;
    CHECK(window.readPixelsRGBA8(pixels, pw, ph));
    CHECK(pw == dm.pixelWidth && ph == dm.pixelHeight);
    const auto marker = [&](unsigned x, unsigned y) {
      auto i = 4 * (pw * y + x);
      return pixels[i] > 245 && pixels[i + 1] < 10 && pixels[i + 2] > 245;
    };
    CHECK(marker(pw / 50, ph / 50));
    CHECK(marker(pw * 13 / 16, ph * 13 / 16) && !marker(pw * 11 / 16, ph * 13 / 16) && !marker(pw * 15 / 16, ph * 13 / 16));
    unsigned ink = 0;
    for (unsigned y = ph / 10; y < ph * 6 / 10; ++y) {
      for (unsigned x = pw / 10; x < pw * 9 / 10; ++x) {
        auto i = 4 * (pw * y + x);
        if (glacier::util::abs(pixels[i] - 255.f * theme.palette.base.r) > 40) {
          ++ink;
        }
      }
    }
    CHECK(ink > 10);
    if (frame == 0 || frame == 3) {
      std::cout << "Backing " << pw << "x" << ph << " density " << dm.pixelDensity << " display " << dm.displayScale << " render " << scale.x << "x" << scale.y << std::endl;
    }
  }
  window.present();
}
} // namespace

int main(int argc, char** argv) {
  useHeadlessDefaults();
  int repeats = 1;
  if (argc > 1) {
    const std::string_view arg(argv[1]);
    const auto result = std::from_chars(arg.data(), arg.data() + arg.size(), repeats);
    if (result.ec != std::errc{} || result.ptr != arg.data() + arg.size() || repeats < 1 || repeats > std::numeric_limits<int>::max() / 96) {
      std::cerr << "Invalid repeat count\n";
      return 2;
    }
  }
  RendererConfig config{};
  config.initialWidth = 960;
  config.initialHeight = 640;
  config.vsync = false;
  Renderer renderer(config);
  CHECK(renderer.isValid());
  auto& primary = renderer.window();
  std::cout << "Platform " << platformKindName(primary.displayMetrics().platform) << " renderer " << primary.graphicsDriverName() << std::endl;
  CHECK(primary.isNativeWindow());
  if (const char* expected = std::getenv("SDL_RENDER_DRIVER")) {
    CHECK(primary.graphicsDriverName() == expected);
  }
  checkNativePopup(renderer);
  if (primary.displayMetrics().platform == PlatformKind::Wayland) {
    checkWaylandPlacement(renderer);
  }
  auto secondary = renderer.device().createWindow({.title = "HiDPI tool window", .width = 480, .height = 320, .vsync = false});
  CHECK(secondary && secondary->isNativeWindow() && secondary->graphicsDriverName() == primary.graphicsDriverName());
  CHECK(secondary->parentWindowId() == primary.nativeWindowId());
  if (primary.displayMetrics().platform == PlatformKind::Headless && primary.graphicsDriverName() == "opengl") {
    primary.resize(2560, 1520);
    exercise(renderer, primary, 7, true);
    primary.resize(config.initialWidth, config.initialHeight);
  }
  float previousDensity = 0;
  for (int i = 0; i < 48 * repeats; ++i) {
    exercise(renderer, primary, i, i < 48 || i % 16 == 0);
    exercise(renderer, *secondary, (i + 7) % 48, i < 48 || i % 16 == 0);
    if (primary.displayMetrics().pixelDensity != previousDensity) {
      previousDensity = primary.displayMetrics().pixelDensity;
      std::cout << "Frame " << i << " primary density " << previousDensity << ", secondary " << secondary->displayMetrics().pixelDensity << std::endl;
    }
  }
  std::cout << 96 * repeats << " frames passed across two windows, 12 scales and four DPI modes" << std::endl;
}
