#pragma once
#include "../Shortcut.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include <SDL3/SDL.h>

namespace glacier::render::sdl {
inline void pointerModifiers(InputEvent& event) {
  const auto mods = SDL_GetModState();
  event.alt = (mods & SDL_KMOD_ALT) != 0;
  event.shift = (mods & SDL_KMOD_SHIFT) != 0;
  event.control = (mods & SDL_KMOD_CTRL) != 0;
}

// The SDL renderer and native SDL windows share the same keyboard mapping.
inline bool decodeKeyDown(const SDL_KeyboardEvent& key, InputEvent& out) {
  out.alt = (key.mod & SDL_KMOD_ALT) != 0;
  out.shift = (key.mod & SDL_KMOD_SHIFT) != 0;
#ifdef __APPLE__
  out.control = (key.mod & SDL_KMOD_GUI) != 0;
#else
  out.control = (key.mod & SDL_KMOD_CTRL) != 0;
#endif
  if (!key.repeat && !(key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) && decodeCharacterShortcut(out, key.key)) {
    return true;
  }

  switch (key.key) {
  case SDLK_N:
  case SDLK_S:
    if (!out.control || (key.key == SDLK_N && out.shift) || (key.mod & SDL_KMOD_ALT) || key.repeat) {
      return false;
    }

    out.type = key.key == SDLK_N ? InputEventType::KeyNew : InputEventType::KeySave;
    break;
  case SDLK_F3:
    if (out.control || (key.mod & SDL_KMOD_ALT)) {
      return false;
    }

    out.type = InputEventType::KeyFindNext;
    break;
  case SDLK_A:
  case SDLK_F:
  case SDLK_O:
    if (!out.control || out.shift || (key.mod & SDL_KMOD_ALT) || key.repeat) {
      return false;
    }

    out.type = key.key == SDLK_A ? InputEventType::KeySelectAll : key.key == SDLK_F ? InputEventType::KeyFind : InputEventType::KeyOpen;
    break;
  case SDLK_C:
  case SDLK_X:
  case SDLK_V:
    if (!out.control || out.shift || (key.mod & SDL_KMOD_ALT)) {
      return false;
    }

    out.type = key.key == SDLK_C ? InputEventType::KeyCopy : key.key == SDLK_X ? InputEventType::KeyCut : InputEventType::KeyPaste;
    break;
  case SDLK_Z:
  case SDLK_Y:
    // AltGr may also set Control. Preserve the resulting text input.
    if (!out.control || (key.mod & SDL_KMOD_ALT) || (key.key == SDLK_Y && out.shift)) {
      return false;
    }

    out.type = key.key == SDLK_Y || out.shift ? InputEventType::KeyRedo : InputEventType::KeyUndo;
    break;
  case SDLK_TAB:
    out.type = InputEventType::KeyTab;
    break;
  case SDLK_LEFT:
    out.type = InputEventType::KeyLeft;
    break;
  case SDLK_RIGHT:
    out.type = InputEventType::KeyRight;
    break;
  case SDLK_SPACE:
    out.type = InputEventType::KeySpace;
    break;
  case SDLK_HOME:
    out.type = InputEventType::KeyHome;
    break;
  case SDLK_END:
    out.type = InputEventType::KeyEnd;
    break;
  case SDLK_APPLICATION:
  case SDLK_F10:
    out.type = InputEventType::KeyMenu;
    break;
  case SDLK_DELETE:
    out.type = InputEventType::KeyDelete;
    break;
  case SDLK_BACKSPACE:
    out.type = InputEventType::KeyBackspace;
    break;
  case SDLK_ESCAPE:
    out.type = InputEventType::KeyEscape;
    break;
  case SDLK_UP:
    out.type = InputEventType::KeyUp;
    break;
  case SDLK_DOWN:
    out.type = InputEventType::KeyDown;
    break;
  case SDLK_RETURN:
  case SDLK_KP_ENTER:
    out.type = InputEventType::KeyEnter;
    break;
  default:
    return false;
  }

  return true;
}
} // namespace glacier::render::sdl
