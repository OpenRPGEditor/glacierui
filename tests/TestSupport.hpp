#pragma once
#include <cstdio>
#include <cstdlib>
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
    if (!(expression)) {                                                                                                                                                                               \
      std::fprintf(stderr, "%s(%d) failed %s\n", __FILE__, __LINE__, #expression);                                                                                                                     \
      std::exit(EXIT_FAILURE);                                                                                                                                                                         \
    }                                                                                                                                                                                                  \
  } while (false)
