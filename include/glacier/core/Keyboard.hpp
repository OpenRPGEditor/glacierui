#ifndef GLACIER_CORE_KEYBOARD_HPP
#define GLACIER_CORE_KEYBOARD_HPP

#include <cstdint>
#include <string>
#include <utility>

namespace glacier {
// Printable shortcut keys use ASCII. Text input and composition are separate.
enum class Key : std::uint8_t {
  Unknown = 0,
  Space = 32,
  Apostrophe = 39,
  Comma = 44,
  Minus = 45,
  Period = 46,
  Slash = 47,
  Digit0 = 48,
  Digit1 = 49,
  Digit2 = 50,
  Digit3 = 51,
  Digit4 = 52,
  Digit5 = 53,
  Digit6 = 54,
  Digit7 = 55,
  Digit8 = 56,
  Digit9 = 57,
  Semicolon = 59,
  Equal = 61,
  A = 65,
  B = 66,
  C = 67,
  D = 68,
  E = 69,
  F = 70,
  G = 71,
  H = 72,
  I = 73,
  J = 74,
  K = 75,
  L = 76,
  M = 77,
  N = 78,
  O = 79,
  P = 80,
  Q = 81,
  R = 82,
  S = 83,
  T = 84,
  U = 85,
  V = 86,
  W = 87,
  X = 88,
  Y = 89,
  Z = 90,
  LeftBracket = 91,
  Backslash = 92,
  RightBracket = 93,
  Grave = 96,
  Backspace = 128,
  Escape = 129,
  Enter = 130,
  Tab = 131,
  Left = 132,
  Right = 133,
  Up = 134,
  Down = 135,
  Home = 136,
  End = 137,
  Delete = 138,
  Menu = 139,
  PageUp = 140,
  PageDown = 141,
  Insert = 142,
  F1 = 143,
  F2 = 144,
  F3 = 145,
  F4 = 146,
  F5 = 147,
  F6 = 148,
  F7 = 149,
  F8 = 150,
  F9 = 151,
  F10 = 152,
  F11 = 153,
  F12 = 154,
  F13 = 155,
  F14 = 156,
  F15 = 157,
  F16 = 158,
  F17 = 159,
  F18 = 160,
  F19 = 161,
  F20 = 162,
  F21 = 163,
  F22 = 164,
  F23 = 165,
  F24 = 166,
};

#if defined(__clang__)
enum class [[clang::flag_enum]] KeyModifier : std::uint8_t {
#else
enum class KeyModifier : std::uint8_t {
#endif
  NoModifier = 0,
  Shift = 1,
  Control = 2,
  Alt = 4,
  Meta = 8,
  AltGr = 16,
};

[[nodiscard]] constexpr KeyModifier operator|(KeyModifier left, KeyModifier right) noexcept {
  return static_cast<KeyModifier>(std::to_underlying(left) | std::to_underlying(right));
}

[[nodiscard]] constexpr KeyModifier operator&(KeyModifier left, KeyModifier right) noexcept {
  return static_cast<KeyModifier>(std::to_underlying(left) & std::to_underlying(right));
}

constexpr KeyModifier& operator|=(KeyModifier& left, KeyModifier right) noexcept {
  left = left | right;
  return left;
}

[[nodiscard]] constexpr bool hasModifier(KeyModifier flags, KeyModifier mask) noexcept {
  return (flags & mask) == mask;
}

[[nodiscard]] constexpr bool isFunctionKey(Key key) noexcept {
  return key >= Key::F1 && key <= Key::F24;
}

[[nodiscard]] std::string keyName(Key key);
[[nodiscard]] std::string shortcutName(Key key, KeyModifier modifiers = KeyModifier::NoModifier);
} // namespace glacier

#endif
