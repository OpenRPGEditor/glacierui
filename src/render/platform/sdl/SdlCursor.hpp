#pragma once

#include "glacier/core/Cursor.hpp"
#include <array>
#include <SDL3/SDL_mouse.h>

namespace glacier::render {
class SdlCursor {
public:
  void apply(SDL_Window* window, Cursor::Shape shape);
  void release();

private:
  std::array<SDL_Cursor*, 12> m_handles{};
};
} // namespace glacier::render
