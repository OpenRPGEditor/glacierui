#include "glacier/core/Image.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "Native.hpp"
#include "PopupOwnerPriv.hpp"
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

  auto custom = device->createShaderProgram(
      {.debugName = "Test", .stages = {{glacier::render::ShaderStage::Vertex, "float4 main(float4 p:POSITION):SV_Position{return p;}", "main", glacier::render::ShaderLanguage::HLSL}}});
  if (!custom->isLinked() || !custom->binary(glacier::render::ShaderStage::Vertex)) {
    return 10;
  }

  auto rejected =
      device->createShaderProgram({.debugName = "Metal only", .stages = {{glacier::render::ShaderStage::Fragment, "fragment float4 test(){return 1;}", "test", glacier::render::ShaderLanguage::MSL}}});
  if (rejected->isLinked() || rejected->lastError().empty()) {
    return 11;
  }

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
      window->resize(704, 396);
    }

    glacier::render::InputEvent e;
    while (window->pollEvent(e)) {
    }

    window->setUserScale(frame < 5 ? 1.f : 1.75f);
    window->beginPass(glacier::Color::rgba(0.05f, 0.1f, 0.2f, 1));
    float w = window->displayMetrics().logicalViewportWidth();
    float h = window->displayMetrics().logicalViewportHeight();
    std::array<glacier::render::Vertex2D, 4> quad = {{{{0, 0}, {0, 0}}, {{w, 0}, {1, 0}}, {{w, h}, {1, 1}}, {{0, h}, {0, 1}}}};
    v->upload(std::as_bytes(std::span(quad)));
    device->drawIndexed(*pipeline, *v, *i, texture.get(), {0, 6, {w * .1f, h * .1f, w * .8f, h * .8f}});
    if (frame == 11) {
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

  return 0;
}
