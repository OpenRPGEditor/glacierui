#pragma once
#include "glacier/render/backends/sdl/SDL3Backend.hpp"

#include "glacier/util/Utilities.hpp"

#include <algorithm>
#include <cstring>
#include <deque>
#include <SDL3/SDL.h>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace glacier::render::sdl {
class SDL3Texture2D;
class SDL3RenderWindow;

struct SDL3SharedState {
  SDL_Window* window = nullptr;
  SDL_Renderer* renderer = nullptr;
  SDL_Renderer* activeRenderer = nullptr;
  bool primaryWindowClaimed = false;
  std::uint32_t primaryWindowId = 0;
  std::uint64_t nextHandle = 1;
  std::vector<SDL3Texture2D*> textures;
  std::unordered_map<std::uint32_t, SDL3RenderWindow*> windowsById;
  std::unordered_map<std::uint32_t, std::deque<InputEvent>> eventQueues;

  void unregisterRenderer(SDL_Renderer* destroyedRenderer);
  void pumpEvents();
};

PlatformKind detectSDLPlatform() noexcept;
} // namespace glacier::render::sdl
