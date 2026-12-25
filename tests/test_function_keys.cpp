#include "glacier/core/Keyboard.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "render/platform/glfw/GlfwKeysPriv.hpp"
#include "render/platform/ShortcutPriv.hpp"

#if GLACIER_WITH_SDL3
#include "render/platform/sdl/SdlKeysPriv.hpp"
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_scancode.h>
#endif

#include <iostream>
#include <string>

int main() {
  namespace render = glacier::render;
  using glacier::Key;
  using glacier::KeyModifier;
  using enum render::InputEventType;
  for (unsigned number = 1; number <= 24; ++number) {
    render::InputEvent event;
    const auto key = render::functionKey(number);
    auto expected = KeyFunction;
    if (key == Key::F3) {
      expected = KeyFindNext;
    } else if (key == Key::F10) {
      expected = KeyMenu;
    }

    if (!render::decodeKeyPress(event, key, key, false) || !event.matches(key) || !event.matchesPhysical(key) || event.type != expected || glacier::shortcutName(key) != "F" + std::to_string(number)) {
      std::cerr << "Failed to translate F" << number << '\n';
      return 1;
    }

    if (render::decodeKeyPress(event, key, key, true) != (key == Key::F3)) {
      return 2;
    }

#if GLACIER_WITH_SDL3
    SDL_KeyboardEvent input{};
    input.key = number <= 12 ? SDLK_F1 + (number - 1) : SDLK_F13 + (number - 13);
    input.mod = SDL_KMOD_LSHIFT;
    render::InputEvent decoded;
    if (!render::sdl::decodeKeyDown(input, decoded) || !decoded.matches(key, KeyModifier::Shift) || decoded.matches(key) || decoded.type != expected) {
      return 3;
    }
#endif
  }

  if (render::functionKey(0) != Key::Unknown || render::functionKey(25) != Key::Unknown) {
    return 4;
  }

  render::InputEvent event;
  constexpr auto redo = KeyModifier::Control | KeyModifier::Shift;
  event.setModifiers(redo);
  if (!render::decodeKeyPress(event, Key::Z, Key::Y, false) || !event.matches(Key::Z, redo) || !event.matchesPhysical(Key::Y, redo) || event.type != KeyRedo) {
    return 5;
  }

  event.setModifiers(KeyModifier::Control);
  if (!render::decodeKeyPress(event, Key::Unknown, Key::C, false) || event.type != KeyCopy || event.matches(Key::Unknown, KeyModifier::Control)) {
    return 6;
  }

  event.setModifiers(KeyModifier::AltGr);
  if (render::decodeKeyPress(event, Key::Q, Key::Q, false)) {
    return 7;
  }

#if GLACIER_WITH_SDL3
  SDL_KeyboardEvent grave{};
  grave.scancode = SDL_SCANCODE_GRAVE;
  grave.key = SDLK_GRAVE;
  if (!render::sdl::decodeKeyDown(grave, event) || !event.matches(Key::Grave) || !event.matchesPhysical(Key::Grave) || event.text != "`") {
    return 8;
  }

  // The same position produces a Cyrillic yo on a Russian keyboard.
  grave.key = U'ё';
  if (!render::sdl::decodeKeyDown(grave, event) || event.matches(Key::Grave) || !event.matchesPhysical(Key::Grave) || event.type != KeyInput) {
    return 9;
  }

  // SDL may normalize the event key to the US Latin symbol. The actual
  // layout still identifies the logical key independently from the position.
  grave.key = SDLK_GRAVE;
  if (!render::sdl::decodeKeyDown(grave, event, U'ё') || event.key != Key::Unknown || event.physicalKey != Key::Grave) {
    return 11;
  }

  if (!render::sdl::decodeKeyDown(grave, event, SDLK_SEMICOLON) || !event.matches(Key::Semicolon) || !event.matchesPhysical(Key::Grave)) {
    return 12;
  }

  SDL_KeyboardEvent digit{};
  digit.key = SDLK_1;
  digit.scancode = SDL_SCANCODE_1;
  if (!render::sdl::decodeKeyDown(digit, event, SDLK_AMPERSAND) || event.key != Key::Unknown || !event.matchesPhysical(Key::Digit1)) {
    return 13;
  }

  SDL_KeyboardEvent copy{};
  copy.key = SDLK_C;
  copy.scancode = SDL_SCANCODE_C;
  copy.mod = SDL_KMOD_LCTRL;
  if (!render::sdl::decodeKeyDown(copy, event, U'с') || event.key != Key::Unknown || event.type != KeyCopy || !event.matchesPhysical(Key::C, KeyModifier::Control)) {
    return 14;
  }

  copy.mod = SDL_KMOD_LCTRL | SDL_KMOD_MODE;
  if (render::sdl::decodeKeyDown(copy, event, SDLK_C)) {
    return 15;
  }

  SDL_KeyboardEvent navigation{};
  navigation.key = SDLK_LEFT;
  navigation.scancode = SDL_SCANCODE_LEFT;
  navigation.mod = SDL_KMOD_LSHIFT;
  if (!render::sdl::decodeKeyDown(navigation, event, SDLK_C) || !event.matches(Key::Left, KeyModifier::Shift) || event.type != KeyLeft) {
    return 16;
  }

  grave.mod = SDL_KMOD_MODE;
  if (render::sdl::decodeKeyDown(grave, event)) {
    return 10;
  }
#endif

  render::glfw::Composition composition;
  constexpr auto plain = KeyModifier::NoModifier;
  if (!composition.consume(Key::Grave, plain, true) || !composition.consume(Key::A, plain, false) || composition.consume(Key::A, plain, false)) {
    return 17;
  }

  if (!composition.consume(Key::Apostrophe, plain, true) || composition.consume(Key::Unknown, KeyModifier::Shift, false) || !composition.consume(Key::E, KeyModifier::Shift, false)) {
    return 18;
  }

  if (!composition.consume(Key::Grave, plain, true) || composition.consume(Key::Escape, plain, false) || composition.consume(Key::Left, plain, false) ||
      composition.consume(Key::Space, plain, false)) {
    return 19;
  }

  if (!composition.consume(Key::Grave, plain, true) || composition.consume(Key::C, KeyModifier::Control, false) || !composition.consume(Key::Grave, plain, true)) {
    return 20;
  }

  composition.reset();
  if (composition.consume(Key::Grave, plain, false)) {
    return 21;
  }

  return 0;
}
