#include "glacier/core/Keyboard.hpp"

#include <string>
#include <utility>

namespace glacier {
std::string keyName(Key key) {
  if (isFunctionKey(key)) {
    return "F" + std::to_string(1 + std::to_underlying(key) - std::to_underlying(Key::F1));
  }

  switch (key) {
  case Key::Space:
    return "Space";
  case Key::Backspace:
    return "Backspace";
  case Key::Escape:
    return "Escape";
  case Key::Enter:
    return "Enter";
  case Key::Tab:
    return "Tab";
  case Key::Left:
    return "Left";
  case Key::Right:
    return "Right";
  case Key::Up:
    return "Up";
  case Key::Down:
    return "Down";
  case Key::Home:
    return "Home";
  case Key::End:
    return "End";
  case Key::Delete:
    return "Delete";
  case Key::Menu:
    return "Menu";
  case Key::PageUp:
    return "Page Up";
  case Key::PageDown:
    return "Page Down";
  case Key::Insert:
    return "Insert";
  default:
    if (key >= Key::Apostrophe && key <= Key::Grave) {
      return {static_cast<char>(key)};
    }

    return {};
  }
}

std::string shortcutName(Key key, KeyModifier modifiers) {
  const auto name = keyName(key);
  if (name.empty()) {
    return {};
  }

  std::string result;
  if (hasModifier(modifiers, KeyModifier::Control)) {
#ifdef __APPLE__
    result += "Cmd+";
#else
    result += "Ctrl+";
#endif
  }

  if (hasModifier(modifiers, KeyModifier::Alt)) {
    result += "Alt+";
  }

  if (hasModifier(modifiers, KeyModifier::AltGr)) {
    result += "AltGr+";
  }

  if (hasModifier(modifiers, KeyModifier::Shift)) {
    result += "Shift+";
  }

  if (hasModifier(modifiers, KeyModifier::Meta)) {
#ifdef __APPLE__
    result += "Ctrl+";
#else
    result += "Meta+";
#endif
  }

  return result + name;
}
} // namespace glacier
