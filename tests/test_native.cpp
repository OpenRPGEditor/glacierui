#include "glacier/core/Image.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/FrameReadback.hpp"
#include "glacier/render/ImageEffect.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/render/ShaderProgram.hpp"
#include "Native.hpp"
#include "PopupOwnerPriv.hpp"
#include "ShaderFixtures.hpp"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <print>
#include <span>
#include <string>
#include <vector>
#if GLACIER_WITH_SDL3
#include <SDL3/SDL_events.h>
#endif
#include <array>
#include <cstdio>
#include <fstream>

#if GLACIER_WITH_SDL3
namespace {
int quitCount(glacier::render::RenderWindow& window) {
  int count = 0;
  glacier::render::InputEvent event{};
  while (window.pollEvent(event)) {
    if (event.type == glacier::render::InputEventType::Quit) {
      ++count;
    }
  }

  return count;
}

bool checkQuit(glacier::render::RenderWindow& mainWindow, glacier::render::RenderWindow& child, glacier::render::RenderWindow& popup) {
  SDL_Event quit{};
  quit.type = SDL_EVENT_QUIT;
  if (!SDL_PushEvent(&quit) || quitCount(child) != 0 || quitCount(popup) != 0 || quitCount(mainWindow) != 1) {
    return false;
  }

  SDL_Event close{};
  close.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
  close.window.windowID = child.nativeWindowId();
  return SDL_PushEvent(&close) && quitCount(mainWindow) == 0 && quitCount(child) == 1 && quitCount(popup) == 0;
}
} // namespace
#endif

namespace {
bool verifyFrameCapture(glacier::render::RenderWindow& window) {
  using glacier::render::FrameReadback;
  using glacier::render::PixelRegion;
  std::vector<std::uint8_t> pixels;
  std::uint32_t width{};
  std::uint32_t height{};
  if (readLastCaptureRGBA8(window, pixels, width, height)) {
    return false;
  }

  const auto draw = [&window](glacier::Color color) {
    window.beginPass(color);
    window.endPass();
  };

  draw(glacier::Color::rgba(1, 0, 0));
  constexpr std::array first{PixelRegion{.x = 8, .y = 8, .width = 1, .height = 1}};
  constexpr std::array outside{PixelRegion{.x = -5, .y = -5, .width = 2, .height = 2}};
  if (!updateFrameCapture(window, {}) || !updateFrameCapture(window, outside) || readLastCaptureRGBA8(window, pixels, width, height) || !updateFrameCapture(window, first)) {
    return false;
  }

  window.present();
  if (!readLastCaptureRGBA8(window, pixels, width, height) || width < 16 || height < 16 || pixels.size() != static_cast<std::size_t>(width) * height * 4) {
    return false;
  }

  const auto red = pixels;
  const auto marked = ((static_cast<std::size_t>(width) * 8) + 8) * 4;
  for (std::size_t index = 0; index < red.size(); ++index) {
    if (red.at(index) != ((index == marked || index == marked + 3) ? 255 : 0)) {
      return false;
    }
  }

  draw(glacier::Color::rgba(0, 1, 0));
  if (!updateFrameCapture(window, {}) || !readLastCaptureRGBA8(window, pixels, width, height) || pixels != red) {
    return false;
  }

  const auto right = static_cast<std::int32_t>(width);
  const auto bottom = static_cast<std::int32_t>(height);
  const std::array changes{
      PixelRegion{.x = -2, .y = -3, .width = 6, .height = 5},        PixelRegion{.x = 2, .y = 1, .width = 4, .height = 4}, PixelRegion{.x = right - 2, .y = bottom - 3, .width = 6, .height = 7},
      PixelRegion{.x = right, .y = bottom, .width = 1, .height = 1}, PixelRegion{.x = 7, .y = 9, .width = 0, .height = 4},
  };
  if (!updateFrameCapture(window, changes)) {
    return false;
  }

  window.present();
  if (window.readPixelsRGBA8(pixels, width, height) || !readLastCaptureRGBA8(window, pixels, width, height) || pixels.size() != red.size()) {
    return false;
  }

  for (std::uint32_t row = 0; row < height; ++row) {
    for (std::uint32_t column = 0; column < width; ++column) {
      const bool green = (column < 4 && row < 2) || (column >= 2 && column < 6 && row >= 1 && row < 5) || (column >= width - 2 && row >= height - 3);
      const auto offset = ((static_cast<std::size_t>(row) * width) + column) * 4;
      if (pixels.at(offset) != red.at(offset) || pixels.at(offset + 1) != (green ? 255 : 0) || pixels.at(offset + 2) != 0 || pixels.at(offset + 3) != (green ? 255 : red.at(offset + 3))) {
        return false;
      }
    }
  }

  // Overwrite both sides of a gap, then bridge it without losing either tail.
  draw(glacier::Color::rgba(0, 0, 1));
  constexpr std::array ends{PixelRegion{.x = 1, .y = 8, .width = 3, .height = 1}, PixelRegion{.x = 10, .y = 8, .width = 4, .height = 1}};
  constexpr std::array bridge{PixelRegion{.x = 3, .y = 8, .width = 9, .height = 1}};
  auto expected = pixels;
  for (std::size_t column = 1; column < 14; ++column) {
    const auto offset = ((static_cast<std::size_t>(width) * 8) + column) * 4;
    expected.at(offset) = 0;
    expected.at(offset + 2) = 255;
    expected.at(offset + 3) = 255;
  }

  if (!updateFrameCapture(window, ends) || !updateFrameCapture(window, bridge) || !readLastCaptureRGBA8(window, pixels, width, height) || pixels != expected) {
    return false;
  }

  window.present();
  const auto partial = pixels;
  draw(glacier::Color::rgba(0, 0, 1));
  if (!readLastCaptureRGBA8(window, pixels, width, height) || pixels != partial || !window.readPixelsRGBA8(pixels, width, height) || pixels.at(2) != 255) {
    return false;
  }

  window.present();
  if (!readLastCaptureRGBA8(window, pixels, width, height) || pixels != partial || !setFrameReadback(window, FrameReadback::Retained)) {
    return false;
  }

  draw(glacier::Color::rgba(1, 1, 1));
  window.present();
  if (!readLastCaptureRGBA8(window, pixels, width, height) || pixels.at(0) != 255 || !setFrameReadback(window, FrameReadback::OnDemand)) {
    return false;
  }

  draw(glacier::Color::rgba(1, 0, 0));
  const bool reset = updateFrameCapture(window, first) && readLastCaptureRGBA8(window, pixels, width, height) && pixels == red;
  window.present();
  return reset;
}
} // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    return 2;
  }

  std::string_view api = argv[1];
  glacier::render::RendererConfig c;
  c.backend = api == "gl"     ? glacier::render::BackendType::OpenGL
              : api == "vk"   ? glacier::render::BackendType::Vulkan
              : api == "dx11" ? glacier::render::BackendType::Direct3D11
                              : glacier::render::BackendType::Direct3D12;
  std::string_view provider = argv[2];
  c.provider = provider == "glfw" ? glacier::render::WindowProvider::GLFW : provider == "sdl" ? glacier::render::WindowProvider::SDL3 : glacier::render::WindowProvider::Win32;
  auto device = glacier::render::createNativeDevice(c);
  if (!device) {
    return 17;
  }

  auto window = device->createWindow({.title = "Glacier native test", .width = 640, .height = 360});
  if (!window) {
    return device->lastError().empty() ? 15 : 1;
  }

  const std::array<uint8_t, 8> pixels{240, 100, 50, 255, 50, 100, 240, 255};
  if (window->setIcon({}) || window->setIcon(glacier::Image::fromRGBA8(2, 1, pixels))) {
    return 12;
  }

  const auto icon = glacier::Image::loadPNG("assets/icons/glacier.png");
  if (icon.isNull()) {
    return 13;
  }

  if (!window->setIcon(icon) && (window->displayMetrics().platform == glacier::render::PlatformKind::X11 || window->displayMetrics().platform == glacier::render::PlatformKind::Windows)) {
    return 14;
  }

  auto custom = device->createShaderProgram({
      .debugName = "Test",
      .stages = {{.stage = glacier::render::ShaderStage::Vertex, .code = glacier::test::shaderSource("position.hlsl"), .entryPoint = "position", .language = glacier::render::ShaderLanguage::HLSL}},
  });
  if (!custom->isLinked() || !custom->binary(glacier::render::ShaderStage::Vertex)) {
    return 10;
  }

  auto rejected = device->createShaderProgram({
      .debugName = "Metal only",
      .stages = {{.stage = glacier::render::ShaderStage::Fragment, .code = glacier::test::shaderSource("solid.metal"), .entryPoint = "color", .language = glacier::render::ShaderLanguage::MSL}},
  });
  if (rejected->isLinked() || rejected->lastError().empty()) {
    return 11;
  }

  std::string effectError;
  const auto swapSource = glacier::test::shaderSource("swap.glsl");
  auto effect = glacier::render::ImageEffect::compile(c.backend, swapSource, effectError);
  if (!effect) {
    std::println(stderr, "{}", effectError);
    return 21;
  }

  const auto alphaEffect = glacier::render::ImageEffect::compile(c.backend, glacier::test::shaderSource("premultiplied.glsl"), effectError);
  auto edge = device->createTexture({.width = 2, .height = 1, .filter = glacier::render::TextureFilter::Linear});
  if (alphaEffect == nullptr || edge == nullptr) {
    return 29;
  }

  constexpr std::array<std::uint8_t, 8> edgePixels{255, 0, 0, 255, 0, 0, 255, 0};
  edge->uploadRGBA8(std::as_bytes(std::span(edgePixels)), 2, 1);

  auto v = device->createBuffer({});
  auto i = device->createBuffer({.type = glacier::render::BufferType::Index});
  auto pipeline = device->createPipeline({});
  auto texture = device->createTexture({.width = 2, .height = 2, .filter = glacier::render::TextureFilter::Nearest});
  std::array<unsigned, 4> colors = {0xff2266ee, 0xff99cc22, 0xffee9911, 0xffbbaabb};
  texture->uploadRGBA8(std::as_bytes(std::span(colors)), 2, 2);
  std::array<unsigned, 6> indices = {0, 1, 2, 2, 3, 0};
  i->upload(std::as_bytes(std::span(indices)));
  if (window->parentWindowId() || !window->nativeWindowId()) {
    return 18;
  }

  for (int frame = 0; frame < 12; frame++) {
    if (frame % 4 == 0) {
      auto child = device->createWindow({.title = "Tool", .width = 240, .height = 120, .vsync = false});
      if (!child || child->parentWindowId() != window->nativeWindowId() || child->nativeWindowId() == window->nativeWindowId()) {
        return 19;
      }

      child->beginPass(glacier::Color::rgba(0.f, 0.f, 1.f, 1.f));
      child->endPass();
      child->present();
      if (!child->isOpen() || child->diagnostics().hasErrors()) {
        return 20;
      }

      const glacier::render::detail::PopupScope scope(*device, *child);
      auto popup = device->createWindow({.title = "Choices", .width = 100, .height = 60, .x = 12, .y = 30, .popupMenu = true});
      if (!popup || !popup->isOpen() || popup->parentWindowId() != child->nativeWindowId()) {
        return 81;
      }

#if GLACIER_WITH_SDL3
      if (provider == "sdl" && !checkQuit(*window, *child, *popup)) {
        return 83;
      }
#endif

      child->close();
      child.reset();
      if (popup->isOpen() || glacier::render::detail::PopupScope::current(*device) != nullptr) {
        return 82;
      }

      popup.reset();
    }

    if (frame == 2 || frame == 7) {
      window->setVSync(frame == 2);
    }

    if (frame == 5) {
      std::swap(colors[0], colors[3]);
      texture->uploadRGBA8(std::as_bytes(std::span(colors)), 2, 2);
      window->resize(672, 378);
    }

    glacier::render::InputEvent e;
    while (window->pollEvent(e)) {
    }

    // Closing the last popup can deliver an older Wayland size on focus return.
    // Set the comparison size after processing those events.
    if (frame == 9) {
      window->resize(704, 396);
    }

    window->setUserScale(frame < 5 ? 1.f : 1.75f);
    window->beginPass(glacier::Color::rgba(0.05f, 0.1f, 0.2f, 1));
    if (frame == 6) {
      // The previous frame has ended and dispatcher-owned references have
      // been released. Per-window native caches must not own the plugin.
      if (!effect->lastError().empty()) {
        return 23;
      }

      const auto previous = std::weak_ptr(effect);
      effect = glacier::render::ImageEffect::compile(c.backend, swapSource, effectError);
      if (!effect || !previous.expired()) {
        return 24;
      }
    }

    float w = window->displayMetrics().logicalViewportWidth();
    float h = window->displayMetrics().logicalViewportHeight();
    std::array<glacier::render::Vertex2D, 4> quad = {{{{0, 0}, {0, 0}}, {{w, 0}, {1, 0}}, {{w, h}, {1, 1}}, {{0, h}, {0, 1}}}};
    v->upload(std::as_bytes(std::span(quad)));
    device->drawIndexed(*pipeline, *v, *i, texture.get(), {0, 6, {w * .1f, h * .1f, w * .8f, h * .8f}});
    if (frame == 5) {
      for (const auto mode : {
               glacier::render::BlendMode::AlphaBlend,
               glacier::render::BlendMode::Opaque,
               glacier::render::BlendMode::Additive,
               glacier::render::BlendMode::Subtractive,
               glacier::render::BlendMode::Multiply,
           }) {
        device->drawIndexed(*pipeline, *v, *i, texture.get(),
                            {.indexCount = 6, .clipRect = {.x = 0, .y = 0, .width = w, .height = h}, .blendMode = mode, .effect = effect, .parameters = {0, 0, 0, 1}});
      }
    }

    if (frame == 11) {
      // Sample halfway between opaque red and transparent blue without blending into the background.
      const glacier::Rect edgeClip{.x = w * 0.49F, .y = h * 0.05F, .width = w * 0.02F, .height = h * 0.03F};
      device->drawIndexed(*pipeline, *v, *i, edge.get(), {.indexCount = 6, .clipRect = edgeClip, .blendMode = glacier::render::BlendMode::Opaque, .effect = alphaEffect});

      // Draw the same texture through an effect and restore its original program.
      device->drawIndexed(*pipeline, *v, *i, texture.get(),
                          {.indexCount = 6, .clipRect = {.x = w * .60F, .y = h * .12F, .width = w * .20F, .height = h * .10F}, .effect = effect, .parameters = {0, 0, 0, 1}});
      device->drawIndexed(*pipeline, *v, *i, texture.get(), {.indexCount = 6, .clipRect = {.x = w * .50F, .y = h * .12F, .width = w * .10F, .height = h * .10F}, .effect = effect});
      device->drawIndexed(*pipeline, *v, *i, texture.get(), {.indexCount = 6, .clipRect = {.x = w * .70F, .y = h * .12F, .width = w * .10F, .height = h * .10F}});

      const glacier::Rect stripe{w * .15f, h * .15f, w * .05f, h * .05f};
      for (auto mode : {glacier::render::BlendMode::Multiply, glacier::render::BlendMode::Subtractive}) {
        device->drawIndexed(*pipeline, *v, *i, texture.get(), {.indexCount = 6, .clipRect = stripe, .blendMode = mode});
      }
    }

    window->endPass();
    if (window->diagnostics().hasErrors()) {
      return 16;
    }

    if (frame == 11) {
      std::vector<uint8_t> pixels;
      unsigned x;
      unsigned y;
      if (!window->readPixelsRGBA8(pixels, x, y) || pixels.size() != size_t(x) * y * 4) {
        return 3;
      }

      if (argc > 3) {
        std::ofstream out(argv[3], std::ios::binary);
        out << "P6\n" << x << " " << y << "\n255\n";
        for (size_t k = 0; k < pixels.size(); k += 4) {
          out.write((char*)&pixels[k], 3);
        }
      }

      for (unsigned n = 0; n < 4; n++) {
        unsigned value;
        memcpy(&value, pixels.data() + 4 * ((y / 4 + (n / 2) * y / 2) * x + x / 4 + (n % 2) * x / 2), 4);
        if (value != colors[n]) {
          fprintf(stderr, "pixel mismatch %x vs %x\n", value, colors[n]);
          return 4;
        }
      }

      const auto edgeOffset = 4 * ((static_cast<std::size_t>(y / 16) * x) + (x / 2));
      if (!alphaEffect->lastError().empty() || edgeOffset + 2 >= pixels.size() || pixels.at(edgeOffset) != 255 || pixels.at(edgeOffset + 2) != 0) {
        std::println(stderr, "Unexpected filtered edge color. Shader diagnostic [{}]", alphaEffect->lastError());
        return 30;
      }

      const auto rowOffset = static_cast<std::size_t>(y / 6) * x;
      const auto identity = 4 * (rowOffset + (x * 11 / 20));
      if (pixels.at(identity) != 0x22 || pixels.at(identity + 2) != 0x99) {
        return 28;
      }

      const auto swapped = 4 * (rowOffset + (2 * x / 3));
      const auto original = 4 * (rowOffset + (3 * x / 4));
      if (!effect->lastError().empty() || pixels.at(swapped) != 0x99 || pixels.at(swapped + 1) != 0xcc || pixels.at(swapped + 2) != 0x22 || pixels.at(original) != 0x22 ||
          pixels.at(original + 2) != 0x99) {
        std::println(stderr, "image effect or restore failed: {}", effect->lastError());
        return 22;
      }

      const auto stripe = 4 * ((y / 6) * x + x / 6);
      if (pixels[stripe] || pixels[stripe + 1] || pixels[stripe + 2] || pixels[stripe + 3] != 255) {
        return 12;
      }

      if (pixels[0] > 25) {
        return 5;
      }

      printf("%s %s %ux%u passed\n", argv[1], argv[2], x, y);
    }

    window->present();
  }

  if (api == "vk" && !verifyFrameCapture(*window)) {
    return 27;
  }

  return 0;
}
