#include "SdlCursor.hpp"

namespace glacier::render {
void SdlCursor::apply(SDL_Window* window, Cursor::Shape shape) {
  // SDL's cursor belongs to the process. Background windows must not change it.
  if (!window || SDL_GetMouseFocus() != window) {
    return;
  }

  static constexpr std::array skTypes{SDL_SYSTEM_CURSOR_DEFAULT,     SDL_SYSTEM_CURSOR_TEXT,        SDL_SYSTEM_CURSOR_POINTER,   SDL_SYSTEM_CURSOR_CROSSHAIR,
                                      SDL_SYSTEM_CURSOR_MOVE,        SDL_SYSTEM_CURSOR_EW_RESIZE,   SDL_SYSTEM_CURSOR_NS_RESIZE, SDL_SYSTEM_CURSOR_NWSE_RESIZE,
                                      SDL_SYSTEM_CURSOR_NESW_RESIZE, SDL_SYSTEM_CURSOR_NOT_ALLOWED, SDL_SYSTEM_CURSOR_WAIT,      SDL_SYSTEM_CURSOR_PROGRESS};
  static_assert(skTypes.size() == std::tuple_size_v<decltype(m_handles)>);
  const auto index = static_cast<size_t>(shape);
  auto* cursor = SDL_GetDefaultCursor();
  if (index > 0 && index < skTypes.size()) {
    auto& handle = m_handles[index];
    if (!handle) {
      handle = SDL_CreateSystemCursor(skTypes[index]);
    }

    if (handle) {
      cursor = handle;
    }
  }

  if (cursor && cursor != SDL_GetCursor()) {
    SDL_SetCursor(cursor);
  }
}

void SdlCursor::release() {
  for (auto& handle : m_handles) {
    if (handle) {
      if (handle == SDL_GetCursor()) {
        SDL_SetCursor(SDL_GetDefaultCursor());
      }

      SDL_DestroyCursor(handle);
      handle = nullptr;
    }
  }
}
} // namespace glacier::render
