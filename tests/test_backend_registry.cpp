#include "glacier/render/BackendRegistry.hpp"
#include "glacier/render/RenderTypes.hpp"

#include "glacier/render/Renderer.hpp"
#if GLACIER_WITH_SDL3
#include <SDL3/SDL.h>
#endif
#include <algorithm>
#include <array>
#include <cstdio>
#include <limits>

int main(int argc, char** argv) {
  if (argc != 3) {
    return 2;
  }

  auto& registry = glacier::render::BackendRegistry::instance();
  glacier::render::RendererConfig custom{.backend = glacier::render::BackendType::Custom, .customBackendName = "Missing"};
  glacier::DiagnosticBag errors(nullptr);
  if (registry.createDevice(custom, errors) || !errors.hasErrors() || !errors.lastError().contains("Missing")) {
    return 3;
  }

  glacier::render::Renderer unavailable(custom);
  if (unavailable.isValid() || unavailable.lastError().empty() || unavailable.window().isOpen()) {
    return 4;
  }

  unavailable.beginFrame(glacier::Theme::dark());
  unavailable.endFrame();
  registry.registerBackend(glacier::render::BackendType::Custom, "Missing", [] {
    return std::unique_ptr<glacier::render::RenderDevice>{};
  });

  glacier::render::Renderer failed(custom);
  if (failed.isValid() || failed.window().isOpen() || failed.lastError().empty()) {
    return 5;
  }

  glacier::render::Renderer noDevice(std::unique_ptr<glacier::render::RenderDevice>{});
  if (noDevice.isValid() || noDevice.lastError().empty()) {
    return 6;
  }

  glacier::render::Renderer headless({.backend = glacier::render::BackendType::Null});
  if (!headless.isValid() || !headless.window().isOpen()) {
    return 7;
  }

  auto& buffer = headless.vertexBuffer();
  auto size = buffer.byteSize();
  std::array<std::byte, 4> pixel{};
  buffer.upload(pixel, std::numeric_limits<size_t>::max());
  if (buffer.lastError().empty() || buffer.byteSize() != size) {
    return 8;
  }

  if (headless.device().createBuffer({.byteSize = std::numeric_limits<size_t>::max()}) || headless.device().lastError().empty()) {
    return 12;
  }

  auto image = headless.device().createTexture({.width = 1, .height = 1});
  image->uploadRGBA8(pixel, 1, 1);
  image->uploadRGBA8(pixel, UINT32_MAX, UINT32_MAX);
  if (image->lastError().empty() || image->width() != 1 || image->height() != 1) {
    return 9;
  }
#if GLACIER_WITH_SDL3
  SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "glacier-no-video-driver", SDL_HINT_OVERRIDE);
#endif
  glacier::render::Renderer noDisplay({.backend = glacier::render::BackendType::Unavailable});
  if (noDisplay.isValid() || noDisplay.lastError().empty() || noDisplay.window().isOpen()) {
    return 10;
  }

  for (auto api : {glacier::render::BackendType::OpenGL, glacier::render::BackendType::Vulkan}) {
    glacier::render::Renderer native({.backend = api, .provider = glacier::render::WindowProvider::SDL3});
    if (native.isValid() || native.lastError().empty() || native.window().isOpen()) {
      return 11;
    }
  }

  const auto names = glacier::render::BackendRegistry::instance().registeredBackends();
  const auto matches = [&](std::string_view name, std::string_view enabled) {
    const auto count = std::ranges::count(names, name);
    if (count == (enabled == "ON" ? 1 : 0)) {
      return true;
    }

    std::fprintf(stderr, "Unexpected registration of %s, configured %s\n", name.data(), enabled.data());
    return false;
  };

  if (!matches("SDL3", "OFF") || !matches("OpenGL", argv[1]) || !matches("Vulkan", argv[2])) {
    return 13;
  }

  const auto preferred = glacier::render::defaultBackend();
  if (glacier::render::RendererConfig{}.backend != preferred || preferred == glacier::render::BackendType::Null) {
    return 14;
  }

  if (preferred != glacier::render::BackendType::Unavailable && !std::ranges::contains(names, glacier::render::backendTypeName(preferred))) {
    return 15;
  }

  return 0;
}
