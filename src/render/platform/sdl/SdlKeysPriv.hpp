#ifndef GLACIER_RENDER_PLATFORM_SDL_SDLKEYS_HPP
#define GLACIER_RENDER_PLATFORM_SDL_SDLKEYS_HPP

#include "glacier/core/Keyboard.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "render/platform/ShortcutPriv.hpp"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_scancode.h>

namespace glacier::render::sdl {
inline KeyModifier modifiers(SDL_Keymod native) {
  KeyModifier flags{};
  if ((native & SDL_KMOD_ALT) != 0) {
    flags |= KeyModifier::Alt;
  }

  if ((native & SDL_KMOD_SHIFT) != 0) {
    flags |= KeyModifier::Shift;
  }

  if ((native & SDL_KMOD_MODE) != 0) {
    flags |= KeyModifier::AltGr;
  }

#ifdef __APPLE__
  constexpr auto primary = SDL_KMOD_GUI;
  constexpr auto secondary = SDL_KMOD_CTRL;
#else
  constexpr auto primary = SDL_KMOD_CTRL;
  constexpr auto secondary = SDL_KMOD_GUI;
#endif
  if ((native & primary) != 0) {
    flags |= KeyModifier::Control;
  }

  if ((native & secondary) != 0) {
    flags |= KeyModifier::Meta;
  }

  return flags;
}

// SDL_PollEvent can pump an entire burst before returning its first event.
// Follow the keyboard events in queue order, including keys without shortcuts.
class PointerModifiers {
public:
  explicit PointerModifiers(SDL_Keymod initial)
  : m_flags(modifiers(initial)) {}

  void observe(const SDL_Event& event) {
    if (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP) {
      m_flags = modifiers(event.key.mod);
    } else if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
      m_flags = KeyModifier::NoModifier;
    }
  }

  void apply(InputEvent& event) const {
    event.setModifiers(m_flags);
  }

private:
  KeyModifier m_flags;
};

inline Key keyCode(SDL_Keycode symbol) {
  if (symbol >= SDLK_F1 && symbol <= SDLK_F12) {
    return functionKey(1 + symbol - SDLK_F1);
  }

  if (symbol >= SDLK_F13 && symbol <= SDLK_F24) {
    return functionKey(13 + symbol - SDLK_F13);
  }

  switch (symbol) {
  case SDLK_BACKSPACE:
    return Key::Backspace;
  case SDLK_ESCAPE:
    return Key::Escape;
  case SDLK_RETURN:
  case SDLK_KP_ENTER:
    return Key::Enter;
  case SDLK_TAB:
    return Key::Tab;
  case SDLK_LEFT:
    return Key::Left;
  case SDLK_RIGHT:
    return Key::Right;
  case SDLK_UP:
    return Key::Up;
  case SDLK_DOWN:
    return Key::Down;
  case SDLK_HOME:
    return Key::Home;
  case SDLK_END:
    return Key::End;
  case SDLK_DELETE:
    return Key::Delete;
  case SDLK_APPLICATION:
    return Key::Menu;
  case SDLK_PAGEUP:
    return Key::PageUp;
  case SDLK_PAGEDOWN:
    return Key::PageDown;
  case SDLK_INSERT:
    return Key::Insert;
  default:
    return characterKey(symbol);
  }
}

inline Key keyPosition(SDL_Scancode position, Key logical) {
  if (position >= SDL_SCANCODE_A && position <= SDL_SCANCODE_Z) {
    return static_cast<Key>(static_cast<int>(Key::A) + (position - SDL_SCANCODE_A));
  }

  if (position >= SDL_SCANCODE_1 && position <= SDL_SCANCODE_9) {
    return static_cast<Key>(static_cast<int>(Key::Digit1) + (position - SDL_SCANCODE_1));
  }

  switch (position) {
  case SDL_SCANCODE_0:
    return Key::Digit0;
  case SDL_SCANCODE_APOSTROPHE:
    return Key::Apostrophe;
  case SDL_SCANCODE_COMMA:
    return Key::Comma;
  case SDL_SCANCODE_MINUS:
    return Key::Minus;
  case SDL_SCANCODE_PERIOD:
    return Key::Period;
  case SDL_SCANCODE_SLASH:
    return Key::Slash;
  case SDL_SCANCODE_SEMICOLON:
    return Key::Semicolon;
  case SDL_SCANCODE_EQUALS:
    return Key::Equal;
  case SDL_SCANCODE_LEFTBRACKET:
    return Key::LeftBracket;
  case SDL_SCANCODE_BACKSLASH:
    return Key::Backslash;
  case SDL_SCANCODE_RIGHTBRACKET:
    return Key::RightBracket;
  case SDL_SCANCODE_GRAVE:
    return Key::Grave;
  default:
    return logical;
  }
}

inline bool decodeKeyDown(const SDL_KeyboardEvent& key, InputEvent& out, SDL_Keycode label = SDLK_UNKNOWN) {
  out.setModifiers(modifiers(key.mod));
  // SDL's default event keycodes can force Latin letters and French digits.
  // Use the unmodified layout label only for physical typewriter positions.
  const auto position = keyPosition(key.scancode, Key::Unknown);
  const bool useLabel = position != Key::Unknown && label != SDLK_UNKNOWN;
  const auto logical = keyCode(useLabel ? label : key.key);
  return decodeKeyPress(out, logical, position == Key::Unknown ? logical : position, key.repeat);
}
} // namespace glacier::render::sdl

#endif
