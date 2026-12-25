#ifndef GLACIER_RENDER_PLATFORM_SHORTCUT_HPP
#define GLACIER_RENDER_PLATFORM_SHORTCUT_HPP

#include "glacier/core/Keyboard.hpp"
#include "glacier/render/platform/RenderWindow.hpp"

#include <utility>

namespace glacier::render {

constexpr Key functionKey(unsigned number) {
  if (number == 0 || number > 24) {
    return Key::Unknown;
  }

  return static_cast<Key>(std::to_underlying(Key::F1) + number - 1);
}

constexpr Key characterKey(unsigned symbol) {
  if (symbol >= 'a' && symbol <= 'z') {
    symbol -= 'a' - 'A';
  }

  if ((symbol >= 'A' && symbol <= 'Z') || (symbol >= '0' && symbol <= '9') || symbol == ' ' || symbol == 39 || (symbol >= ',' && symbol <= '/') || symbol == ';' || symbol == '=' ||
      (symbol >= '[' && symbol <= ']') || symbol == 96) {
    return static_cast<Key>(symbol);
  }

  return Key::Unknown;
}

inline bool decodeKeyPress(InputEvent& event, Key logical, Key physical, bool repeat) {
  using enum InputEventType;
  event.text.clear();
  event.key = logical;
  event.physicalKey = physical;
  if (isFunctionKey(logical)) {
    if (repeat && logical != Key::F3) {
      return false;
    }

    if (logical == Key::F3) {
      if (event.control || event.alt || event.meta || event.altGr) {
        return false;
      }

      event.type = KeyFindNext;
    } else if (logical == Key::F10 && !event.control && !event.alt && !event.meta && !event.altGr) {
      event.type = KeyMenu;
    } else {
      event.type = KeyFunction;
    }

    return true;
  }

  switch (logical) {
  case Key::Backspace:
    event.type = KeyBackspace;
    return true;
  case Key::Escape:
    event.type = KeyEscape;
    return true;
  case Key::Enter:
    event.type = KeyEnter;
    return true;
  case Key::Tab:
    event.type = KeyTab;
    return true;
  case Key::Left:
    event.type = KeyLeft;
    return true;
  case Key::Right:
    event.type = KeyRight;
    return true;
  case Key::Up:
    event.type = KeyUp;
    return true;
  case Key::Down:
    event.type = KeyDown;
    return true;
  case Key::Home:
    event.type = KeyHome;
    return true;
  case Key::End:
    event.type = KeyEnd;
    return true;
  case Key::Delete:
    event.type = KeyDelete;
    return true;
  case Key::Menu:
    event.type = KeyMenu;
    return true;
  case Key::Space:
    event.type = KeySpace;
    return true;
  case Key::Insert:
  case Key::PageUp:
  case Key::PageDown:
    event.type = KeyInput;
    return true;
  default:
    break;
  }

  // Do not consume dead keys or AltGr combinations intended for composition.
  if (event.altGr || event.meta || event.alt) {
    return false;
  }

  if (!event.control) {
    if (repeat || event.shift) {
      return false;
    }

    if (logical >= Key::Apostrophe && logical <= Key::Grave) {
      event.type = KeyCharacter;
      event.text.assign(1, static_cast<char>(logical));
      return true;
    }

    // An unlabelled physical key can still be bound explicitly by a client.
    event.type = KeyInput;
    return physical != Key::Unknown;
  }

  // Keep conventional editing shortcuts on non-Latin keyboards.
  const Key command = logical == Key::Unknown ? physical : logical;
  if (event.shift && command != Key::Z && command != Key::S) {
    return false;
  }

  switch (command) {
  case Key::Z:
    event.type = event.shift ? KeyRedo : KeyUndo;
    return true;
  case Key::Y:
    event.type = KeyRedo;
    return true;
  case Key::C:
    event.type = KeyCopy;
    return true;
  case Key::X:
    event.type = KeyCut;
    return true;
  case Key::V:
    event.type = KeyPaste;
    return true;
  case Key::N:
    event.type = KeyNew;
    return !repeat;
  case Key::S:
    event.type = KeySave;
    return !repeat;
  case Key::A:
    event.type = KeySelectAll;
    return !repeat;
  case Key::F:
    event.type = KeyFind;
    return !repeat;
  case Key::O:
    event.type = KeyOpen;
    return !repeat;
  default:
    event.type = KeyInput;
    return !repeat && command != Key::Unknown;
  }
}
} // namespace glacier::render

#endif
