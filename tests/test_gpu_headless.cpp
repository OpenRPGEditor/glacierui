#include "glacier/Glacier.hpp"
#include "glacier/render/RenderJob.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/util/Math.hpp"
#include "TestSupport.hpp"

#include <algorithm>

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace {

void saveScreenshotIfRequested(const std::string& name, const std::vector<std::uint8_t>& rgba, std::uint32_t width, std::uint32_t height) {
  const char* dirEnv = std::getenv("GLACIER_SCREENSHOT_DIR");
  if (!dirEnv || dirEnv[0] == '\0' || rgba.size() < static_cast<std::size_t>(width) * height * 4u) {
    return;
  }

  const std::filesystem::path dir(dirEnv);
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  const std::filesystem::path path = dir / (name + ".ppm");
  std::ofstream out(path, std::ios::binary);
  if (!out) {
    return;
  }

  out << "P6\n" << width << " " << height << "\n255\n";
  for (std::size_t i = 0; i + 3 < rgba.size(); i += 4) {
    out.put(static_cast<char>(rgba[i + 0]));
    out.put(static_cast<char>(rgba[i + 1]));
    out.put(static_cast<char>(rgba[i + 2]));
  }
}

bool approx(float a, float b, float eps = 1e-3f) {
  return std::fabs(a - b) <= eps;
}

std::size_t countDifferentPixels(const std::vector<std::uint8_t>& a, const std::vector<std::uint8_t>& b, int threshold = 2) {
  CHECK(a.size() == b.size());
  std::size_t diff = 0;
  for (std::size_t i = 0; i + 3 < a.size(); i += 4) {
    if (glacier::util::abs(static_cast<int>(a[i + 0]) - static_cast<int>(b[i + 0])) > threshold || glacier::util::abs(static_cast<int>(a[i + 1]) - static_cast<int>(b[i + 1])) > threshold ||
        glacier::util::abs(static_cast<int>(a[i + 2]) - static_cast<int>(b[i + 2])) > threshold) {
      ++diff;
    }
  }

  return diff;
}

std::size_t countDifferentPixelsInRect(const std::vector<std::uint8_t>& a, const std::vector<std::uint8_t>& b, std::uint32_t w, std::uint32_t h, const glacier::Rect& region, int threshold = 2) {
  const int x0 = glacier::util::clamp(static_cast<int>(region.x), 0, static_cast<int>(w));
  const int y0 = glacier::util::clamp(static_cast<int>(region.y), 0, static_cast<int>(h));
  const int x1 = glacier::util::clamp(static_cast<int>(region.right()), 0, static_cast<int>(w));
  const int y1 = glacier::util::clamp(static_cast<int>(region.bottom()), 0, static_cast<int>(h));
  std::size_t diff = 0;
  for (int y = y0; y < y1; ++y) {
    for (int x = x0; x < x1; ++x) {
      const std::size_t idx = (static_cast<std::size_t>(y) * w + static_cast<std::size_t>(x)) * 4u;
      if (glacier::util::abs(static_cast<int>(a[idx + 0]) - static_cast<int>(b[idx + 0])) > threshold || glacier::util::abs(static_cast<int>(a[idx + 1]) - static_cast<int>(b[idx + 1])) > threshold ||
          glacier::util::abs(static_cast<int>(a[idx + 2]) - static_cast<int>(b[idx + 2])) > threshold) {
        ++diff;
      }
    }
  }

  return diff;
}

std::size_t countNonBgPixels(const std::vector<std::uint8_t>& pixels, const glacier::Color& bg, int threshold = 6) {
  const int br = static_cast<int>(glacier::util::clamp(bg.r, 0.0f, 1.0f) * 255.0f + 0.5f);
  const int bgG = static_cast<int>(glacier::util::clamp(bg.g, 0.0f, 1.0f) * 255.0f + 0.5f);
  const int bb = static_cast<int>(glacier::util::clamp(bg.b, 0.0f, 1.0f) * 255.0f + 0.5f);
  std::size_t count = 0;
  for (std::size_t i = 0; i + 3 < pixels.size(); i += 4) {
    if (glacier::util::abs(static_cast<int>(pixels[i + 0]) - br) > threshold || glacier::util::abs(static_cast<int>(pixels[i + 1]) - bgG) > threshold ||
        glacier::util::abs(static_cast<int>(pixels[i + 2]) - bb) > threshold) {
      ++count;
    }
  }

  return count;
}

void testMathUtilities() {

  // Scalar math
  CHECK(glacier::util::min(3, 7) == 3);
  CHECK(glacier::util::max(3, 7) == 7);
  CHECK(glacier::util::clamp(15, 0, 10) == 10);
  CHECK(glacier::util::clamp(-4, 0, 10) == 0);
  CHECK(glacier::util::abs(-9) == 9);
  int sa = 1;
  int sb = 2;
  glacier::util::swap(sa, sb);
  CHECK(sa == 2 && sb == 1);
  CHECK(approx(glacier::util::saturate(-0.5f), 0.0f));
  CHECK(approx(glacier::util::saturate(1.7f), 1.0f));
  CHECK(approx(glacier::util::lerp(10.0f, 20.0f, 0.25f), 12.5f));
  CHECK(approx(glacier::util::invLerp(10.0f, 20.0f, 15.0f), 0.5f));
  CHECK(approx(glacier::util::invLerp(5.0f, 5.0f, 5.0f), 0.0f));
  CHECK(approx(glacier::util::linearSweep(0.0f, 10.0f, 3.0f), 3.0f));
  CHECK(approx(glacier::util::linearSweep(10.0f, 2.0f, 4.0f), 6.0f));
  CHECK(approx(glacier::util::floor(-1.2f), -2.0f));
  CHECK(approx(glacier::util::ceil(1.2f), 2.0f));
  CHECK(approx(glacier::util::round(2.6f), 3.0f));
  CHECK(glacier::util::isPowerOfTwo(64) && !glacier::util::isPowerOfTwo(63));
  CHECK(glacier::util::upperPowerOfTwo(33) == 64);

  // Vec2 math
  const glacier::Vec2 v1{3.0f, 4.0f};
  const glacier::Vec2 v2{1.0f, -2.0f};
  CHECK(glacier::util::add(v1, v2) == (glacier::Vec2{4.0f, 2.0f}));
  CHECK(glacier::util::sub(v1, v2) == (glacier::Vec2{2.0f, 6.0f}));
  CHECK(glacier::util::mul(v1, 2.0f) == (glacier::Vec2{6.0f, 8.0f}));
  CHECK(approx(glacier::util::dot(v1, v2), -5.0f));
  CHECK(approx(glacier::util::lengthSqr(v1), 25.0f));
  CHECK(approx(glacier::util::length(v1), 5.0f));
  CHECK(approx(glacier::util::invLength(v1), 0.2f));
  CHECK(approx(glacier::util::invLength({0.0f, 0.0f}, -1.0f), -1.0f));
  const glacier::Vec2 rot = glacier::util::rotate({1.0f, 0.0f}, 0.0f, 1.0f);
  CHECK(approx(rot.x, 0.0f) && approx(rot.y, 1.0f));
  CHECK(glacier::util::clampVec2({-5.0f, 20.0f}, {0.0f, 0.0f}, {10.0f, 10.0f}) == (glacier::Vec2{0.0f, 10.0f}));
  CHECK(glacier::util::lerpVec2({0.0f, 0.0f}, {10.0f, 20.0f}, 0.5f) == (glacier::Vec2{5.0f, 10.0f}));

  // Rect math
  const glacier::Rect r{10.0f, 20.0f, 100.0f, 50.0f};
  CHECK(glacier::util::rectFromMinMax({10.0f, 20.0f}, {110.0f, 70.0f}) == r);
  CHECK(glacier::util::rectCenter(r) == (glacier::Vec2{60.0f, 45.0f}));
  CHECK(approx(glacier::util::rectArea(r), 5000.0f));
  CHECK(glacier::util::rectExpand(r, 5.0f) == (glacier::Rect{5.0f, 15.0f, 110.0f, 60.0f}));
  CHECK(glacier::util::rectInset(r, glacier::Margins::uniform(5.0f)) == (glacier::Rect{15.0f, 25.0f, 90.0f, 40.0f}));
  CHECK(glacier::util::rectTranslate(r, {3.0f, -4.0f}) == (glacier::Rect{13.0f, 16.0f, 100.0f, 50.0f}));
  const glacier::Rect clipped = glacier::util::rectClipWith(r, {50.0f, 30.0f, 100.0f, 100.0f});
  CHECK(clipped == (glacier::Rect{50.0f, 30.0f, 60.0f, 40.0f}));
  CHECK(glacier::util::rectOverlaps(r, {50.0f, 30.0f, 10.0f, 10.0f}));
  CHECK(!glacier::util::rectOverlaps(r, {200.0f, 200.0f, 10.0f, 10.0f}));
  CHECK(glacier::util::rectContainsPoint(r, {60.0f, 45.0f}));
  CHECK(glacier::util::rectContainsRect(r, {20.0f, 25.0f, 50.0f, 20.0f}));
  const auto [hl, hr] = glacier::util::rectSplitHorizontal(r, 40.0f, 4.0f);
  CHECK(hl == (glacier::Rect{10.0f, 20.0f, 40.0f, 50.0f}));
  CHECK(hr == (glacier::Rect{54.0f, 20.0f, 56.0f, 50.0f}));
  const auto [vt, vb] = glacier::util::rectSplitVertical(r, 20.0f, 2.0f);
  CHECK(vt == (glacier::Rect{10.0f, 20.0f, 100.0f, 20.0f}));
  CHECK(vb == (glacier::Rect{10.0f, 42.0f, 100.0f, 28.0f}));

  // Color math
  const glacier::Color c = glacier::Color::fromHex(0x5CC8F2, 1.0f);
  float h = 0.0f;
  float s = 0.0f;
  float v = 0.0f;
  glacier::util::colorRGBtoHSV(c.r, c.g, c.b, h, s, v);
  float rr = 0.0f;
  float gg = 0.0f;
  float bb = 0.0f;
  glacier::util::colorHSVtoRGB(h, s, v, rr, gg, bb);
  CHECK(approx(c.r, rr, 1e-2f) && approx(c.g, gg, 1e-2f) && approx(c.b, bb, 1e-2f));
  CHECK(glacier::util::colorContrastRatio(glacier::Color::fromHex(0xFFFFFF), glacier::Color::fromHex(0x000000)) > 20.0f);
  CHECK(glacier::util::hashString("dock.inspector") == glacier::util::hashString("dock.inspector"));
  const glacier::Color roundtrip = glacier::util::unpackColorABGR32(glacier::util::packColorABGR32(c));
  CHECK(approx(c.r, roundtrip.r, 1e-2f) && approx(c.g, roundtrip.g, 1e-2f) && approx(c.b, roundtrip.b, 1e-2f));

  glacier::util::TextFilter filter("Glacier");
  CHECK(filter.passFilter("glacierui engine"));
  CHECK(!filter.passFilter("unrelated"));
}

} // namespace

int main(int argc, const char* const* argv) {
  testMathUtilities();
  glacier::render::RendererConfig cfg{};
  if (argc == 2 && std::string_view(argv[1]) == "--vk") {
    cfg.backend = glacier::render::BackendType::Vulkan;
  } else if (argc == 2 && std::string_view(argv[1]) == "--gl") {
    cfg.backend = glacier::render::BackendType::OpenGL;
    useHeadlessDefaults();
  } else {
    return EXIT_FAILURE;
  }

  cfg.windowTitle = "GlacierUI GPU Headless Test";
  cfg.initialWidth = 1024;
  cfg.initialHeight = 720;
  cfg.vsync = false;

  glacier::render::Renderer renderer(cfg);
  CHECK(renderer.isValid());
  // This fixture samples fixed pixel rectangles. The HiDPI suite tests scaled geometry.
  renderer.window().setHiDpiMode(glacier::render::HiDpiMode::PhysicalPixels);
  const auto& primaryWin = renderer.window();
  std::cout << "Backend: " << renderer.device().backendName() << " | Driver: " << primaryWin.graphicsDriverName() << " | NativeWindow: " << (primaryWin.isNativeWindow() ? "YES" : "NO")
            << " | Platform: " << glacier::render::platformKindName(primaryWin.displayMetrics().platform) << '\n';

  CHECK(renderer.device().backendType() == cfg.backend);
  CHECK(primaryWin.graphicsDriverName() == glacier::render::backendTypeName(cfg.backend));
  CHECK(primaryWin.width() == cfg.initialWidth);
  CHECK(primaryWin.height() == cfg.initialHeight);
  CHECK(primaryWin.isNativeWindow());
  CHECK(primaryWin.graphicsDriverName() != "software");
  CHECK(primaryWin.graphicsDriverName() != "null");

  glacier::Theme darkTheme = glacier::Theme::glacier();
  glacier::Theme lightTheme = glacier::Theme::light();
  darkTheme.metrics.transitionMs = lightTheme.metrics.transitionMs = 0.f;

  for (int frame = 0; frame < 8; ++frame) {
    renderer.beginFrame(darkTheme);
    renderer.drawRectFilled({.width = static_cast<float>(frame + 1), .height = 16}, darkTheme.palette.accent);
    renderer.endFrameAsync();
    CHECK(renderer.recordingWindow() == nullptr);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (renderer.presentationPending() && std::chrono::steady_clock::now() < deadline) {
      std::this_thread::yield();
    }

    CHECK(!renderer.presentationPending());
    CHECK(renderer.isValid());
  }

  bool presented = false;
  renderer.window().schedule({
      .stage = glacier::render::RenderStage::AfterPresent,
      .run =
          [&](auto&, auto&) {
            presented = true;
          },
  });
  renderer.beginFrame(darkTheme);
  renderer.endFrameAsync();
  CHECK(presented && !renderer.presentationPending());

  renderer.beginFrame(darkTheme);
  renderer.drawRectFilled({.width = 10, .height = 10}, darkTheme.palette.accent);
  renderer.endFrameAsync();

  renderer.beginFrame(darkTheme);
  for (int i = 0; i < 4096; ++i) {
    renderer.drawRectFilled({float(i % 64), float(i / 64), 1, 1}, darkTheme.palette.accent);
  }

  CHECK(renderer.drawList().commands.size() == 1);
  CHECK(renderer.drawList().commands.front().indexCount == 4096 * 6);
  renderer.beginLayer();
  renderer.endLayer(.5f);
  renderer.drawRectFilled({.width = 1, .height = 1}, darkTheme.palette.accent);
  CHECK(renderer.drawList().commands.size() == 1);

  renderer.beginLayer();
  renderer.drawRectFilled({0, 0, 4, 4}, darkTheme.palette.base);
  renderer.drawRectFilled({0, 4, 4, 4}, darkTheme.palette.base);
  renderer.endLayer(.6f);
  renderer.drawRectFilled({4, 0, 4, 4}, darkTheme.palette.base);
  renderer.pushClipRect({0, 0, 16, 16});
  renderer.drawRectFilled({4, 4, 4, 4}, darkTheme.palette.base);
  renderer.popClipRect();
  CHECK(renderer.drawList().commands.size() == 4);
  renderer.endFrame(false);
  const auto& batches = renderer.drawList().commands;
  CHECK(batches.size() == 4);
  CHECK(batches.front().indexCount == 4097 * 6);
  CHECK(batches[1].beginLayer && batches[1].endLayerOpacity == .6f && batches[1].indexCount == 12);
  CHECK(batches[2].clipRect != batches[3].clipRect);

  auto readFrame = [&](glacier::render::RenderWindow& win, std::vector<std::uint8_t>& out, std::uint32_t& outW, std::uint32_t& outH) {
    const bool ok = win.readPixelsRGBA8(out, outW, outH);
    CHECK(ok && outW > 0 && outH > 0);
    win.present();
  };

  // Keep additive and ordinary sprites separate even when sharing one texture.
  {
    using enum glacier::render::BlendMode;
    std::array<glacier::render::Vertex2D, 4> corners{{{{0, 0}, {0, 0}}, {{48, 0}, {1, 0}}, {{48, 48}, {1, 1}}, {{0, 48}, {0, 1}}}};
    const auto image = glacier::Image::fromRGBA8(1, 1, std::array<uint8_t, 4>{255, 255, 255, 255});
    renderer.window().schedule({glacier::render::RenderStage::Background, [&](auto& target, auto&) {
                                  for (auto& v : corners) {
                                    v.colorABGR = 0xff000080;
                                  }

                                  CHECK(target.drawImageQuad(corners, image, Opaque));
                                  for (auto& v : corners) {
                                    v.colorABGR = 0x8000ff00;
                                  }

                                  CHECK(target.drawImageQuad(corners, image, Additive));
                                  CHECK(target.drawImageQuad(corners, image, Additive));
                                  for (auto& v : corners) {
                                    v.position.x += 24;
                                    v.colorABGR = 0xffff0000;
                                  }

                                  CHECK(target.drawImageQuad(corners, image));
                                  for (auto& v : corners) {
                                    v.position.x += 24;
                                    v.colorABGR = 0xff808080;
                                  }

                                  CHECK(target.drawImageQuad(corners, image, Opaque));
                                  for (auto& v : corners) {
                                    v.colorABGR = 0x80000080;
                                  }

                                  CHECK(target.drawImageQuad(corners, image, Subtractive));
                                  for (auto& v : corners) {
                                    v.colorABGR = 0xffff80ff;
                                  }

                                  CHECK(target.drawImageQuad(corners, image, Multiply));
                                  corners[0].uv.x = -1;
                                  CHECK(!target.drawImageQuad(corners, image));
                                }});
    renderer.beginFrame(darkTheme);
    renderer.endFrame(false);
    const auto& commands = renderer.drawList().commands;
    CHECK(commands.size() == 6 && commands[1].indexCount == 12);
    std::vector<uint8_t> output;
    uint32_t width{}, height{};
    readFrame(renderer.window(), output, width, height);
    const auto tinted = (12 * width + 56) * 4;
    CHECK(output[tinted] >= 62 && output[tinted] <= 66 && output[tinted + 1] >= 62 && output[tinted + 1] <= 66 && output[tinted + 2] == 128);
    const auto mixed = (12 * width + 8) * 4;
    const auto blue = (12 * width + 32) * 4;
    CHECK(output[mixed] >= 126 && output[mixed] <= 130 && output[mixed + 1] >= 250 && output[mixed + 2] == 0);
    CHECK(output[blue] == 0 && output[blue + 1] == 0 && output[blue + 2] == 255);
  }

  // Branch and leaf icons preserve their aspect ratio inside column zero.
  {
    glacier::TreeView tree;
    tree.setGeometry({0, 0, 220, 110});
    const auto icon = glacier::Image::fromRGBA8(2, 1, std::array<uint8_t, 8>{255, 0, 255, 255, 255, 0, 255, 255});
    auto& parent = tree.addRootItem("Root", icon);
    auto& child = parent.children.emplace_back();
    child.label = "Leaf";
    child.labelColor = glacier::Color::fromHex(0x00ff00);
    child.icon = icon;
    child.columns = {"42"};
    tree.addRootItem("Standalone", icon);
    for (bool columns : {false, true}) {
      if (columns) {
        tree.setHeaders({"Name", "Value"});
        tree.setFirstColumnWidth(104);
      }

      renderer.beginFrame(darkTheme);
      tree.render(renderer, darkTheme);
      renderer.endFrame(false);
      std::vector<uint8_t> output;
      uint32_t width{}, height{};
      readFrame(renderer.window(), output, width, height);
      auto magenta = [&](unsigned x, int row, int y) {
        const auto offset = 4 * ((unsigned(tree.rowRect(row).y) + y) * width + x);
        return output[offset] == 255 && !output[offset + 1] && output[offset + 2] == 255;
      };

      CHECK(magenta(32, 0, 10) && !magenta(32, 0, 2));
      CHECK(magenta(48, 1, 10) && !magenta(48, 1, 2));
      CHECK(magenta(32, 2, 10));
      bool tinted = false;
      for (unsigned y = unsigned(tree.rowRect(1).y); y < unsigned(tree.rowRect(1).bottom()); ++y) {
        for (unsigned x = 58; x < 100; ++x) {
          const auto offset = 4 * (y * width + x);
          tinted |= output[offset + 1] > 170 && output[offset] < 80 && output[offset + 2] < 80;
        }
      }

      CHECK(tinted);
      CHECK(tree.handleClick({32, tree.rowRect(0).y + 10}) && tree.selectedRow() == 0 && tree.rowCount() == 3);
      CHECK(tree.handleClick({48, tree.rowRect(1).y + 10}) && tree.selectedRow() == 1);
      CHECK(tree.cellText(1, 0) == "Leaf");
    }
  }

  // Two sampling modes can share the same source image in a single frame.
  {
    const std::array<std::uint8_t, 8> pixels{255, 0, 0, 255, 0, 0, 255, 255};
    const auto image = glacier::Image::fromRGBA8(2, 1, pixels);
    const auto tiles = image.withFilter(glacier::render::TextureFilter::Nearest);
    renderer.beginFrame(darkTheme);
    renderer.drawImage({0, 0, 64, 16}, image);
    renderer.drawImageRegion({0, 16, 64, 16}, tiles, {0, 0, 1, 1});
    const auto smooth = tiles.withFilter(glacier::render::TextureFilter::Linear);
    const glacier::Rect strip{.y = 32, .width = 64, .height = 16};
    renderer.drawImage(strip, smooth);
    renderer.drawImage(strip, image);
    const auto& draws = renderer.drawList().commands;
    CHECK(draws.size() == 3);
    CHECK(draws.front().textureHandle == draws.back().textureHandle);
    CHECK(draws.back().indexCount == 12);
    renderer.endFrame(false);
    std::vector<std::uint8_t> output;
    std::uint32_t width{};
    std::uint32_t height{};
    readFrame(renderer.window(), output, width, height);
    const auto red = [&](unsigned x, unsigned y) {
      return output[(y * width + x) * 4];
    };

    CHECK(red(31, 8) > 0 && red(31, 8) < 255);
    CHECK(red(31, 24) == 255 && red(32, 24) == 0);
  }

  // --- 1. Nested clip rect intersection & GPU culling ---
  renderer.beginFrame(darkTheme);
  renderer.pushClipRect({100.0f, 100.0f, 200.0f, 200.0f});
  renderer.pushClipRect({250.0f, 150.0f, 200.0f, 200.0f});
  const glacier::Rect intersected = renderer.currentClipRect();
  CHECK(intersected == (glacier::Rect{250.0f, 150.0f, 50.0f, 150.0f}));
  const std::size_t cmdsBeforeCull = renderer.drawList().commands.size();
  renderer.drawRectFilled({0.0f, 0.0f, 50.0f, 50.0f}, darkTheme.palette.accent);
  CHECK(renderer.drawList().commands.size() == cmdsBeforeCull); // Culled outside clip
  renderer.drawRectFilled({260.0f, 160.0f, 20.0f, 20.0f}, darkTheme.palette.accent);
  CHECK(renderer.drawList().commands.size() == cmdsBeforeCull + 1);
  renderer.popClipRect();
  renderer.popClipRect();
  renderer.endFrame(false);

  std::vector<std::uint8_t> clipFrame;
  std::uint32_t cw = 0;
  std::uint32_t ch = 0;
  readFrame(renderer.window(), clipFrame, cw, ch);
  CHECK(countNonBgPixels(clipFrame, darkTheme.palette.windowBg) > 100);

  // --- 2. Every UI widget interaction & GPU pixel verification ---
  glacier::Window shell("GlacierUI Gallery", {0.0f, 0.0f, 1024.0f, 720.0f});
  const glacier::Rect content = shell.contentsRect();
  auto* menuBar = shell.emplaceChild<glacier::MenuBar>();
  menuBar->setGeometry({content.x, content.y, content.width, 26.0f});
  glacier::Menu* fileMenu = menuBar->addMenu("&File");
  glacier::Action saveAct("&Save");
  saveAct.setShortcut("Ctrl+S");
  bool saveTriggered = false;
  auto saveConn = saveAct.triggered.connectScoped([&](bool) {
    saveTriggered = true;
  });

  fileMenu->addAction(&saveAct);
  CHECK(menuBar->handleMouseMove({content.x + 20.0f, content.y + 12.0f}));
  CHECK(menuBar->handleAccelerator('f') && menuBar->openMenuIndex() == 0);
  CHECK(menuBar->handleAccelerator('s') && saveTriggered && menuBar->openMenuIndex() == -1);

  auto* toolBar = shell.emplaceChild<glacier::ToolBar>();
  toolBar->setGeometry({content.x, content.y + 26.0f, content.width, 32.0f});
  toolBar->addAction(&saveAct);
  toolBar->addSeparator();
  CHECK(toolBar->handleMouseMove({content.x + 20.0f, content.y + 40.0f}));
  saveTriggered = false;
  CHECK(toolBar->handleClick({content.x + 20.0f, content.y + 40.0f}) && saveTriggered);

  auto* statusBar = shell.emplaceChild<glacier::StatusBar>();
  statusBar->setGeometry({0.0f, 696.0f, 1024.0f, 24.0f});
  statusBar->showMessage("GPU Verification Active");

  auto* check = shell.emplaceChild<glacier::CheckBox>("Enable Bloom");
  check->setGeometry({20.0f, 104.0f, 220.0f, 28.0f});
  check->setChecked(false);

  auto* edit = shell.emplaceChild<glacier::LineEdit>("GlacierUI");
  edit->setGeometry({20.0f, 142.0f, 220.0f, 28.0f});
  edit->setFocused(false);

  auto* btn = shell.emplaceChild<glacier::PushButton>("Apply");
  btn->setGeometry({20.0f, 180.0f, 120.0f, 28.0f});

  auto* combo = shell.emplaceChild<glacier::ComboBox>();
  combo->setGeometry({20.0f, 218.0f, 220.0f, 28.0f});
  combo->addItem("Vulkan");
  combo->addItem("OpenGL");
  combo->setCurrentIndex(0);

  auto* slider = shell.emplaceChild<glacier::Slider>(0.0f, 100.0f, 20.0f);
  slider->setGeometry({20.0f, 256.0f, 220.0f, 28.0f});

  auto* spin = shell.emplaceChild<glacier::SpinBox>(0, 10, 3);
  spin->setGeometry({20.0f, 294.0f, 160.0f, 28.0f});
  CHECK(spin->handleMouseMove(glacier::util::rectCenter(spin->plusButtonRect())));
  CHECK(spin->handleClick(glacier::util::rectCenter(spin->plusButtonRect())) && spin->value() == 4);
  CHECK(spin->handleClick(glacier::util::rectCenter(spin->minusButtonRect())) && spin->value() == 3);

  auto* dspin = shell.emplaceChild<glacier::DoubleSpinBox>(0.0, 10.0, 2.5);
  dspin->setSingleStep(0.5);
  dspin->setGeometry({20.0f, 332.0f, 160.0f, 28.0f});
  CHECK(dspin->handleClick(glacier::util::rectCenter(dspin->plusButtonRect())) && approx(static_cast<float>(dspin->value()), 3.0f));
  CHECK(dspin->handleClick(glacier::util::rectCenter(dspin->minusButtonRect())) && approx(static_cast<float>(dspin->value()), 2.5f));

  auto* bar = shell.emplaceChild<glacier::ProgressBar>(0.0f, 100.0f, 25.0f);
  bar->setGeometry({20.0f, 370.0f, 220.0f, 24.0f});

  auto* group = shell.emplaceChild<glacier::GroupBox>("Settings");
  auto* groupLayout = group->setLayout<glacier::VBoxLayout>();
  groupLayout->setMargins(glacier::Margins::uniform(8.0f));
  auto* lbl = group->emplaceChild<glacier::Label>("Discrete GPU");
  groupLayout->addWidget(lbl);
  group->setGeometry({20.0f, 408.0f, 220.0f, 80.0f});
  CHECK(group->contentsRect().y == 408.0f + glacier::GroupBox::skTitleHeight);

  auto* tabs = shell.emplaceChild<glacier::TabWidget>();
  tabs->setGeometry({280.0f, 104.0f, 700.0f, 276.0f});
  auto* tabPage0 = tabs->emplaceChild<glacier::Widget>();
  auto* tab0Layout = tabPage0->setLayout<glacier::VBoxLayout>();
  tab0Layout->setMargins(glacier::Margins::uniform(10.0f));
  auto* tabPage1 = tabs->emplaceChild<glacier::Widget>();
  auto* tab1Layout = tabPage1->setLayout<glacier::VBoxLayout>();
  tab1Layout->setMargins(glacier::Margins::uniform(10.0f));
  auto* table = tabPage0->emplaceChild<glacier::TableView>();
  table->setHeaders({"Key", "Value"});
  table->addRow({"GPU", "RX 6700 XT"});
  table->addRow({"Backend", std::string(primaryWin.graphicsDriverName())});
  table->setSelectedRow(0);
  tab0Layout->addWidget(table, 1);
  auto* tabLbl = tabPage1->emplaceChild<glacier::Label>("Second Tab");
  tab1Layout->addWidget(tabLbl);
  tab1Layout->addStretch(1);
  tabs->addTab(tabPage0, "Data");
  tabs->addTab(tabPage1, "Extra");

  auto* splitter = shell.emplaceChild<glacier::Splitter>(glacier::Orientation::Horizontal);
  splitter->setGeometry({280.0f, 400.0f, 700.0f, 260.0f});
  auto* tree = splitter->emplaceChild<glacier::TreeView>();
  auto& rootNode = tree->addRootItem("Scene");
  rootNode.children.push_back(glacier::TreeNode{"Camera", true, {}});
  rootNode.children.push_back(glacier::TreeNode{"Mesh", true, {}});
  tree->setSelectedRow(1);
  auto* scroll = splitter->emplaceChild<glacier::ScrollArea>();
  auto* scrollInner = scroll->emplaceChild<glacier::Widget>();
  auto* scrollVBox = scrollInner->setLayout<glacier::VBoxLayout>();
  scrollVBox->setMargins(glacier::Margins::uniform(6.0f));
  scrollVBox->setSpacing(6.0f);
  for (int i = 0; i < 16; ++i) {
    scrollVBox->addWidget(scrollInner->emplaceChild<glacier::CheckBox>("Item " + std::to_string(i)));
  }

  scroll->setContentWidget(scrollInner);
  splitter->setWidgets(tree, scroll);
  splitter->setRatio(0.45f);
  CHECK(scroll->maxScrollY() > 0.0f);
  CHECK(scroll->handleWheel(-2.0f, glacier::util::rectCenter(scroll->geometry())));
  CHECK(scroll->scrollOffsetY() > 0.0f);
  CHECK(scroll->scrollbarThumbRect().height > 0.0f);

  const glacier::Vec2 splitCenter = glacier::util::rectCenter(splitter->handleRect());
  CHECK(splitter->handleMouseDown(splitCenter));
  CHECK(splitter->handleMouseMove({splitCenter.x + 60.0f, splitCenter.y}));
  splitter->handleMouseUp();
  CHECK(splitter->ratio() > 0.45f);

  CHECK(tree->handleMouseMove({tree->geometry().x + 20.0f, tree->geometry().y + 10.0f}));
  CHECK(tree->hoveredRow() == 0);
  CHECK(tree->handleClick({tree->geometry().x + 20.0f, tree->geometry().y + 10.0f})); // collapse
  CHECK(!rootNode.expanded);
  CHECK(tree->handleClick({tree->geometry().x + 20.0f, tree->geometry().y + 10.0f})); // expand
  CHECK(rootNode.expanded);

  auto renderShell = [&](const glacier::Theme& th) {
    renderer.beginFrame(th);
    shell.render(renderer, th);
    menuBar->renderOpenPopup(renderer, th);
    renderer.endFrame(false);
  };

  renderShell(darkTheme);
  std::vector<std::uint8_t> frameA;
  std::uint32_t fw = 0;
  std::uint32_t fh = 0;
  readFrame(renderer.window(), frameA, fw, fh);
  CHECK(countNonBgPixels(frameA, darkTheme.palette.windowBg) > 20000);

  // Toggle CheckBox, focus LineEdit, move Slider, advance ProgressBar, switch Tab -> verify GPU pixels actually changed!
  check->setChecked(true);
  edit->setFocused(true);
  slider->setValueFromPosition(slider->trackRect().right() - 4.0f);
  CHECK(approx(slider->value(), 100.0f, 1.0f));
  bar->setValue(85.0f);
  tabs->setCurrentIndex(1);

  renderShell(darkTheme);
  std::vector<std::uint8_t> frameB;
  readFrame(renderer.window(), frameB, fw, fh);
  saveScreenshotIfRequested("01_widgets_dark", frameB, fw, fh);
  CHECK(countDifferentPixelsInRect(frameA, frameB, fw, fh, check->geometry()) > 20);
  CHECK(countDifferentPixelsInRect(frameA, frameB, fw, fh, edit->geometry()) > 20);
  CHECK(countDifferentPixelsInRect(frameA, frameB, fw, fh, slider->geometry()) > 20);
  CHECK(countDifferentPixelsInRect(frameA, frameB, fw, fh, bar->geometry()) > 20);
  CHECK(countDifferentPixelsInRect(frameA, frameB, fw, fh, tabs->geometry()) > 500);

  // Also capture dark theme on tab 0 with TableView + open File menu dropdown
  tabs->setCurrentIndex(0);
  menuBar->setOpenMenuIndex(0);
  renderShell(darkTheme);
  std::vector<std::uint8_t> menuFrame;
  readFrame(renderer.window(), menuFrame, fw, fh);
  saveScreenshotIfRequested("02_widgets_dark_menu_open", menuFrame, fw, fh);
  menuBar->closeMenus();

  // Theme switch (dark -> light) updates framebuffer substantially.
  renderShell(lightTheme);
  std::vector<std::uint8_t> lightFrame;
  readFrame(renderer.window(), lightFrame, fw, fh);
  saveScreenshotIfRequested("03_widgets_light", lightFrame, fw, fh);
  CHECK(countDifferentPixels(frameB, lightFrame) > fw * fh / 2);

  // Dialog modal overlay renders visibly on top.
  glacier::Dialog dlg("About GlacierUI", {360.0f, 240.0f, 320.0f, 160.0f});
  auto* dlgLayout = dlg.setLayout<glacier::VBoxLayout>();
  dlgLayout->setMargins(glacier::Margins::uniform(16.0f));
  dlgLayout->setSpacing(10.0f);
  dlgLayout->addWidget(dlg.emplaceChild<glacier::Label>("Native Dock + Glacier Math"));
  dlgLayout->addStretch(1);
  dlgLayout->addWidget(dlg.emplaceChild<glacier::PushButton>("Close"), 0, glacier::Alignment::Trailing);
  dlg.setOpen(true);
  renderer.beginFrame(darkTheme);
  shell.render(renderer, darkTheme);
  dlg.render(renderer, darkTheme);
  renderer.endFrame(false);
  std::vector<std::uint8_t> dlgFrame;
  readFrame(renderer.window(), dlgFrame, fw, fh);
  saveScreenshotIfRequested("04_dialog_modal_dark", dlgFrame, fw, fh);
  CHECK(countDifferentPixelsInRect(frameB, dlgFrame, fw, fh, dlg.geometry()) > 500);
  dlg.accept();
  CHECK(!dlg.isOpen() && dlg.result() == glacier::DialogCode::Accepted);

  // --- 3. DockManager with REAL Native OS Windows (no software overlays!) ---
  glacier::dock::WindowManager winMgr(renderer.device());
  glacier::dock::DockManager dockMgr(&winMgr);
  glacier::Widget central;
  glacier::dock::DockWidget leftDock("Hierarchy");
  glacier::dock::DockWidget rightDock("Inspector");
  glacier::dock::DockWidget bottomDock("Console");

  auto* leftBtn = leftDock.emplaceChild<glacier::PushButton>("Scene Root");
  leftDock.setContentWidget(leftBtn);

  auto* rightContent = rightDock.emplaceChild<glacier::Widget>();
  auto* rightLayout = rightContent->setLayout<glacier::VBoxLayout>();
  rightLayout->setMargins(glacier::Margins::uniform(8.0f));
  rightLayout->setSpacing(6.0f);
  auto* rightLbl = rightContent->emplaceChild<glacier::Label>("Inspector Live");
  auto* rightBtn = rightContent->emplaceChild<glacier::PushButton>("Redock");
  rightLayout->addWidget(rightLbl);
  rightLayout->addWidget(rightBtn);
  rightDock.setContentWidget(rightContent);

  auto* bottomLbl = bottomDock.emplaceChild<glacier::Label>("Console OK");
  bottomDock.setContentWidget(bottomLbl);

  dockMgr.setCentralWidget(&central);
  dockMgr.addDockWidget(&leftDock, glacier::dock::DockArea::Left);
  dockMgr.addDockWidget(&rightDock, glacier::dock::DockArea::Right);
  dockMgr.addDockWidget(&bottomDock, glacier::dock::DockArea::Bottom);
  dockMgr.layout({0.0f, 0.0f, 1024.0f, 720.0f});

  const auto dividerFrame = [&](const std::string& name) {
    renderer.beginFrame(darkTheme);
    dockMgr.render(renderer, darkTheme);
    renderer.endFrame(false);
    std::vector<std::uint8_t> pixels;
    readFrame(renderer.window(), pixels, fw, fh);
    saveScreenshotIfRequested(name, pixels, fw, fh);
    return pixels;
  };

  const auto idleGrip = dividerFrame("22_grip_idle");
  glacier::render::InputEvent gripEvent{};
  gripEvent.type = glacier::render::InputEventType::MouseMove;
  const glacier::Rect edge{leftDock.geometry().right(), 0, 5, leftDock.geometry().height};
  gripEvent.x = edge.x + 1;
  gripEvent.y = edge.height * .5f;
  dockMgr.handleEvent(gripEvent);
  const auto hoverGrip = dividerFrame("23_grip_hover");
  CHECK(countDifferentPixelsInRect(idleGrip, hoverGrip, fw, fh, edge) > 1000);
  gripEvent.type = glacier::render::InputEventType::MouseLeave;
  dockMgr.handleEvent(gripEvent);
  const auto leftGrip = dividerFrame("28_grip_leave");
  CHECK(countDifferentPixelsInRect(idleGrip, leftGrip, fw, fh, edge) == 0);
  gripEvent.type = glacier::render::InputEventType::MouseDown;
  gripEvent.button = 1;
  dockMgr.handleEvent(gripEvent);
  const auto heldGrip = dividerFrame("24_grip_held");
  CHECK(countDifferentPixelsInRect(hoverGrip, heldGrip, fw, fh, edge) > 1000);
  gripEvent.type = glacier::render::InputEventType::MouseMove;
  gripEvent.x += 40;
  dockMgr.handleEvent(gripEvent);
  CHECK(glacier::util::abs(leftDock.geometry().right() - edge.x - 40) < .01f);
  gripEvent.type = glacier::render::InputEventType::KeyEscape;
  dockMgr.handleEvent(gripEvent);
  CHECK(glacier::util::abs(leftDock.geometry().right() - edge.x) < .01f);

  glacier::render::InputEvent drag{};
  drag.type = glacier::render::InputEventType::MouseDown;
  drag.button = 1;
  drag.x = rightDock.geometry().x + 20;
  drag.y = 10;
  dockMgr.handleEvent(drag);
  drag.type = glacier::render::InputEventType::MouseMove;
  drag.x -= 50;
  drag.leftButtonHeld = true;
  dockMgr.handleEvent(drag);
  CHECK(dockMgr.isDragging() && rightDock.area() == glacier::dock::DockArea::Right);
  drag.leftButtonHeld = false;
  dockMgr.handleEvent(drag);
  CHECK(!dockMgr.isDragging() && dockMgr.dropPreview().width == 0);

  // Preview a tab drop on the hierarchy and cancel without moving the inspector.
  const glacier::Vec2 target = glacier::util::rectCenter(leftDock.geometry());
  CHECK(dockMgr.handleEvent({.type = glacier::render::InputEventType::MouseDown, .x = rightDock.geometry().x + 20, .y = 10, .button = 1}));
  CHECK(dockMgr.handleEvent({.type = glacier::render::InputEventType::MouseMove, .x = target.x, .y = target.y}));
  CHECK(dockMgr.isDragging() && dockMgr.dropPreview().width > 0);
  renderer.beginFrame(darkTheme);
  dockMgr.render(renderer, darkTheme);
  renderer.endFrame(false);
  std::vector<std::uint8_t> placement;
  readFrame(renderer.window(), placement, fw, fh);
  saveScreenshotIfRequested("08_dock_placement", placement, fw, fh);
  dockMgr.cancelDrag();
  CHECK(rightDock.area() == glacier::dock::DockArea::Right);

  // Float Inspector into a REAL native window.
  const glacier::Rect floatBounds{180.0f, 140.0f, 360.0f, 260.0f};
  dockMgr.setFloatingWindowBorders(false);
  dockMgr.floatDockWidget(&rightDock, floatBounds);
  CHECK(rightDock.isFloating());
  CHECK(dockMgr.hasNativeFloatingWindow(&rightDock));
  CHECK(winMgr.windowCount() == 1);

  glacier::render::RenderWindow* inspectorWin = dockMgr.floatingWindowFor(&rightDock);
  CHECK(inspectorWin != nullptr);
  CHECK(inspectorWin->isNativeWindow());
  CHECK(inspectorWin->parentWindowId() == renderer.window().nativeWindowId());
  CHECK(!inspectorWin->isBordered());
  dockMgr.setFloatingWindowBorders(true);
  inspectorWin = dockMgr.floatingWindowFor(&rightDock);
  CHECK(inspectorWin && inspectorWin->isBordered());
  CHECK(inspectorWin->nativeWindowId() != renderer.window().nativeWindowId());
  CHECK(inspectorWin->title() == "Inspector");
  CHECK(inspectorWin->width() == 360 && inspectorWin->height() == 260);
  CHECK(inspectorWin->graphicsDriverName() == renderer.window().graphicsDriverName());

  // Verify floating dock is NOT drawn as a software overlay in the main window!
  std::vector<std::uint8_t> mainWithFloat;
  renderer.beginFrame(darkTheme);
  dockMgr.render(renderer, darkTheme);
  renderer.endFrame(false);
  readFrame(renderer.window(), mainWithFloat, fw, fh);
  saveScreenshotIfRequested("05_dock_main_without_overlay", mainWithFloat, fw, fh);

  rightDock.setVisible(false);
  renderer.beginFrame(darkTheme);
  dockMgr.render(renderer, darkTheme);
  renderer.endFrame(false);
  std::vector<std::uint8_t> mainWithHidden;
  readFrame(renderer.window(), mainWithHidden, fw, fh);
  rightDock.setVisible(true);
  CHECK(countDifferentPixelsInRect(mainWithFloat, mainWithHidden, fw, fh, floatBounds) == 0);

  // Render floating dock into its OWN native OS window and verify real GPU pixels (incl. font glyphs)!
  CHECK(dockMgr.renderFloatingWindow(&rightDock, renderer, darkTheme, false));
  std::vector<std::uint8_t> secPixels;
  std::uint32_t sw = 0;
  std::uint32_t sh = 0;
  readFrame(*inspectorWin, secPixels, sw, sh);
  saveScreenshotIfRequested("06_dock_floating_native_inspector", secPixels, sw, sh);
  CHECK(sw == 360 && sh == 260);
  const std::size_t secNonBg = countNonBgPixels(secPixels, darkTheme.palette.windowBg);
  CHECK(secNonBg > 20000);
  // Check header region (top 24px) AND content region both rendered non-uniform pixels (text glyphs/button!)
  const std::size_t headerNonSurface = countNonBgPixels(std::vector<std::uint8_t>(secPixels.begin(), secPixels.begin() + static_cast<std::ptrdiff_t>(sw * 24u * 4u)), darkTheme.palette.surfaceHover);
  CHECK(headerNonSurface > 20);

  // Verify TWO simultaneous native floating windows with distinct IDs & independent GPU framebuffers!
  dockMgr.floatDockWidget(&leftDock, {580.0f, 160.0f, 280.0f, 220.0f});
  CHECK(winMgr.windowCount() == 2);
  glacier::render::RenderWindow* hierarchyWin = dockMgr.floatingWindowFor(&leftDock);
  CHECK(hierarchyWin != nullptr && hierarchyWin->isNativeWindow());
  CHECK(hierarchyWin->nativeWindowId() != inspectorWin->nativeWindowId());
  CHECK(dockMgr.renderFloatingWindow(&leftDock, renderer, darkTheme, false));
  std::vector<std::uint8_t> hierPixels;
  std::uint32_t hw = 0;
  std::uint32_t hh = 0;
  readFrame(*hierarchyWin, hierPixels, hw, hh);
  saveScreenshotIfRequested("07_dock_floating_native_hierarchy", hierPixels, hw, hh);
  CHECK(hw == 280 && hh == 220);
  CHECK(countNonBgPixels(hierPixels, darkTheme.palette.windowBg) > 10000);

  // Save layout -> redock both -> confirm native windows destroyed -> restore layout -> confirm re-spawned!
  glacier::Settings dockSettings;
  dockMgr.saveLayout(dockSettings);
  dockMgr.redockWidget(&rightDock, glacier::dock::DockArea::Right);
  dockMgr.redockWidget(&leftDock, glacier::dock::DockArea::Left);
  CHECK(winMgr.windowCount() == 0);
  CHECK(dockMgr.floatingWindowCount() == 0);
  CHECK(!rightDock.isFloating() && !leftDock.isFloating());

  dockMgr.restoreLayout(dockSettings);
  CHECK(rightDock.isFloating() && leftDock.isFloating());
  CHECK(winMgr.windowCount() == 2);
  CHECK(dockMgr.hasNativeFloatingWindow(&rightDock));
  CHECK(dockMgr.hasNativeFloatingWindow(&leftDock));

  // Simulate OS window close -> syncFloatingWindows() automatically redocks & cleans up!
  dockMgr.floatingWindowFor(&rightDock)->close();
  dockMgr.syncFloatingWindows();
  CHECK(!rightDock.isFloating());
  CHECK(winMgr.windowCount() == 1);

  // Cleanup remaining floating window.
  dockMgr.redockWidget(&leftDock, glacier::dock::DockArea::Left);
  CHECK(winMgr.windowCount() == 0);

  const auto icon = glacier::Image::loadPNG("assets/icons/apply.png");
  CHECK(!icon.isNull());
  glacier::PushButton plain("Apply");
  glacier::PushButton combined("Apply");
  glacier::PushButton imageOnly;
  glacier::PushButton disabled;
  combined.setIcon(icon);
  imageOnly.setIcon(icon);
  disabled.setIcon(icon);
  disabled.setEnabled(false);
  plain.setGeometry({20, 40, 80, 32});
  combined.setGeometry({110, 40, 104, 32});
  imageOnly.setGeometry({224, 40, 32, 32});
  disabled.setGeometry({266, 40, 32, 32});
  renderer.beginFrame(darkTheme);
  for (auto* button : {&plain, &combined, &imageOnly, &disabled}) {
    button->render(renderer, darkTheme);
  }

  renderer.endFrame(false);
  std::vector<std::uint8_t> buttons;
  readFrame(renderer.window(), buttons, fw, fh);
  const auto green = [&](unsigned x, unsigned y) {
    return buttons.at((y * fw + x) * 4 + 1);
  };

  CHECK(green(240, 56) > green(282, 56) && green(282, 56) > green(300, 56));
  saveScreenshotIfRequested("13_buttons", buttons, fw, fh);

  glacier::Action buildAction("Build");
  glacier::Action runAction("Run");
  saveAct.setIcon(icon);
  toolBar->addAction(&buildAction);
  toolBar->addAction(&runAction);
  toolBar->setMovable(true);
  const glacier::Rect row = toolBar->geometry();
  glacier::render::InputEvent grip{};
  grip.type = glacier::render::InputEventType::MouseDown;
  grip.button = 1;
  grip.x = row.x + 6;
  grip.y = row.y + 14;
  toolBar->handleEvent(renderer, grip);
  grip.type = glacier::render::InputEventType::MouseUp;
  grip.y += 70;
  toolBar->handleEvent(renderer, grip);
  CHECK(toolBar->isFloating());
  CHECK(toolBar->floatingWindow()->parentWindowId() == renderer.window().nativeWindowId());
  toolBar->renderFloating(renderer, darkTheme, false);
  readFrame(*toolBar->floatingWindow(), secPixels, sw, sh);
  saveScreenshotIfRequested("20_toolbar", secPixels, sw, sh);
  saveTriggered = false;
  toolBar->handleClick({30, 14});
  CHECK(saveTriggered);
  toolBar->floatingWindow()->close();
  toolBar->pollFloatingEvents();
  CHECK(!toolBar->isFloating() && toolBar->geometry().y == row.y);

  // Drive transitions with exact frame times so GPU speed cannot affect the result.
  glacier::Theme animated = glacier::Theme::dark();
  animated.metrics.transitionMs = 140;
  glacier::PushButton motionButton("Save");
  motionButton.setGeometry({16, 12, 120, 32});
  glacier::ProgressBar motionBar;
  motionBar.setGeometry({16, 52, 240, 22});
  motionBar.setRange(0, 100);
  motionBar.setValue(20);
  const auto sample = [&](int ms, const std::string& name) {
    renderer.beginFrame(renderer.window(), animated, glacier::FrameClock::time_point{} + std::chrono::milliseconds(ms));
    motionButton.render(renderer, animated);
    motionBar.render(renderer, animated);
    renderer.endFrame(false);
    std::vector<std::uint8_t> frame;
    readFrame(renderer.window(), frame, fw, fh);
    if (!name.empty()) {
      saveScreenshotIfRequested(name, frame, fw, fh);
    }

    return frame;
  };

  const auto before = sample(0, "30_before");
  motionButton.setPressed(true);
  motionBar.setValue(90);
  const auto firstMotionFrame = sample(10, "");
  CHECK(firstMotionFrame == before);
  const auto midway = sample(80, "31_midway");
  const auto after = sample(150, "32_after");
  CHECK(countDifferentPixelsInRect(before, midway, fw, fh, motionButton.geometry()) > 400);
  CHECK(countDifferentPixelsInRect(midway, after, fw, fh, motionButton.geometry()) > 400);
  animated.metrics.transitionMs = 0;
  motionButton.setPressed(false);
  motionBar.setValue(20);
  CHECK(sample(151, "") == before);

  motionBar.setValue(50);
  const auto splitLabel = sample(160, "34_progress_contrast");
  unsigned darkInk = 0;
  unsigned lightInk = 0;
  for (unsigned y = 55; y < 71; ++y) {
    for (unsigned x = 120; x < 152; ++x) {
      const auto greenChannel = splitLabel.at(4 * (y * fw + x) + 1);
      darkInk += x < 136 && greenChannel < 100;
      lightInk += x >= 136 && greenChannel > 160;
    }
  }

  CHECK(darkInk > 5 && lightInk > 5);

  // The compact download bar must leave room above and below the digits.
  animated.metrics.cornerRadius = 0;
  for (const int value : {0, 100}) {
    motionBar.setGeometry({.x = 16, .y = 52, .width = 40, .height = 16});
    motionBar.setValue(static_cast<float>(value));
    const auto compact = sample(170 + value, "");
    int left = 56;
    int right = 16;
    int top = 68;
    int bottom = 52;
    for (int row = 53; row < 67; ++row) {
      for (int column = 19; column < 53; ++column) {
        const auto green = compact.at((4 * ((static_cast<std::size_t>(row) * fw) + static_cast<std::size_t>(column))) + 1);
        if (value == 0 ? green > 160 : green < 100) {
          left = glacier::util::min(left, column);
          right = glacier::util::max(right, column);
          top = glacier::util::min(top, row);
          bottom = glacier::util::max(bottom, row);
        }
      }
    }

    CHECK(right > left && bottom > top);
    CHECK(top > 53 && bottom < 66);
    CHECK(std::abs(left + right - 71) <= 2);
    CHECK(std::abs(top + bottom - 119) <= 2);
  }

  const auto shadowFrame = [&](glacier::Theme theme, bool enabled) {
    theme.metrics.enableDropShadows = enabled;
    renderer.beginFrame(theme);
    renderer.drawRectFilled({0, 0, 200, 160}, theme.palette.surface);
    renderer.drawDropShadow({20, 20, 120, 80}, 6);
    renderer.drawRectFilled({20, 20, 120, 80}, theme.palette.base, 6);
    renderer.endFrame(false);
    std::vector<std::uint8_t> frame;
    readFrame(renderer.window(), frame, fw, fh);
    return frame;
  };

  for (const auto& palette : {darkTheme, lightTheme}) {
    const auto off = shadowFrame(palette, false);
    const auto on = shadowFrame(palette, true);
    CHECK(countDifferentPixelsInRect(on, off, fw, fh, {25, 100, 110, 5}) > 200);
    CHECK(countDifferentPixelsInRect(on, off, fw, fh, {25, 112, 110, 5}) == 0);
  }

  // --- 4. Font asset & HarfBuzz TextShaper ---
  glacier::FontManager fonts;
  CHECK(fonts.defaultFontFileExists());
  glacier::TextShaper shaper;
  const glacier::ShapedRun faRun = shaper.shape("سلام گلیشیر", 15.0f);
  CHECK(faRun.direction == glacier::TextDirection::RightToLeft && faRun.glyphs.size() > 0);
  const glacier::ShapedRun jpRun = shaper.shape("こんにちは氷河UI", 15.0f);
  CHECK(jpRun.script == glacier::TextScript::Japanese && jpRun.glyphs.size() > 0);

  std::cout << "Headless rendering tests passed "
            << "(driver=" << primaryWin.graphicsDriverName() << ", primary=" << fw << "x" << fh << ", floatingNonBg=" << secNonBg << ", headerGlyphPx=" << headerNonSurface
            << ", HarfBuzz=" << (glacier::TextShaper::isHarfBuzzAvailable() ? "ON" : "Fallback") << ")\n";
  return 0;
}
