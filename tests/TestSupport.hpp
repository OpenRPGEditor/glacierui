#pragma once
#include <stdexcept>
#include <string>
#if GLACIER_WITH_SDL3
#include <SDL3/SDL_hints.h>
#endif

inline void useHeadlessDefaults() {
#if GLACIER_WITH_SDL3
  // Explicit driver selections for the native display matrix take priority.
  SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "offscreen", SDL_HINT_DEFAULT);
  SDL_SetHintWithPriority(SDL_HINT_RENDER_DRIVER, "opengl", SDL_HINT_DEFAULT);
#endif
}

#define CHECK(expression)                                                                                                                                                                              \
  do {                                                                                                                                                                                                 \
    if (!(expression))                                                                                                                                                                                 \
      throw std::runtime_error(std::string(__FILE__) + "(" + std::to_string(__LINE__) + ") failed " #expression);                                                                                      \
  } while (false)
