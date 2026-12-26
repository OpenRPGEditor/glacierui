#ifndef GLACIER_TEST_SUPPORT_HPP
#define GLACIER_TEST_SUPPORT_HPP
#include <cstdio> // IWYU pragma: keep (stderr)
#include <cstdlib>
#include <print>
#include <source_location>
#include <string_view>
#if GLACIER_WITH_SDL3
#include <SDL3/SDL_hints.h>
#endif

inline void useHeadlessDefaults() {
#if GLACIER_WITH_SDL3
  // Explicit driver selections for the native display matrix take priority.
  SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "offscreen", SDL_HINT_DEFAULT);
#endif
}

inline void checkTest(bool passed, std::string_view expression, std::source_location location = std::source_location::current()) {
  if (!passed) {
    std::println(stderr, "{}({}) failed {}", location.file_name(), location.line(), expression);
    std::quick_exit(EXIT_FAILURE);
  }
}

#define CHECK(expression) checkTest(static_cast<bool>(expression), #expression)
#endif
