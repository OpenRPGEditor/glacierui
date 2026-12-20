#pragma once

#include "glacier/core/Types.hpp"

#include <SDL3/SDL.h>

namespace glacier::render {
// Wayland requires the compositor move request to use the original button serial.
// SDL performs that request during its hit test, before delivering queued events.
class SdlMoveRegion {
public:
  void update(SDL_Window* window, Rect region) {
    const bool enable = region.width > 0 && region.height > 0;
    m_region = region;
    if (enable != m_installed && SDL_SetWindowHitTest(window, enable ? hitTest : nullptr, enable ? this : nullptr)) {
      m_installed = enable;
    }
  }

private:
  static SDL_HitTestResult SDLCALL hitTest(SDL_Window*, const SDL_Point* point, void* context) {
    const auto& region = static_cast<SdlMoveRegion*>(context)->m_region;
    return region.contains({float(point->x), float(point->y)}) ? SDL_HITTEST_DRAGGABLE : SDL_HITTEST_NORMAL;
  }

  Rect m_region{};
  bool m_installed = false;
};
} // namespace glacier::render
