#pragma once
#include "glacier/core/Image.hpp"

#include <SDL3/SDL.h>

namespace glacier::render {
inline bool setSdlIcon(SDL_Window* window, const Image& icon) {
  if (!window) {
    return false;
  }

  // SDL borrows the buffer only for the lifetime of this surface.
  auto* surface = SDL_CreateSurfaceFrom(int(icon.width()), int(icon.height()), SDL_PIXELFORMAT_RGBA32, const_cast<uint8_t*>(icon.rgba8().data()), int(icon.width() * 4));
  if (!surface) {
    return false;
  }

  const bool applied = SDL_SetWindowIcon(window, surface);
  SDL_DestroySurface(surface);
  return applied;
}
} // namespace glacier::render
