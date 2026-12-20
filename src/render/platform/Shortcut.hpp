#pragma once
#include "glacier/render/platform/RenderWindow.hpp"

namespace glacier::render {
// Character shortcuts are discrete key presses. Leave composing, repeated
// text and the system's modifier combinations to the native keyboard.
inline bool decodeCharacterShortcut(InputEvent& event, unsigned key) {
  if (event.alt || event.control || event.shift) {
    return false;
  }

  if (key >= 'a' && key <= 'z') {
    key -= 'a' - 'A';
  }

  if (!(key >= 'A' && key <= 'Z') && !(key >= '0' && key <= '9')) {
    return false;
  }

  event.type = InputEventType::KeyCharacter;
  event.text.assign(1, static_cast<char>(key));
  return true;
}
} // namespace glacier::render
