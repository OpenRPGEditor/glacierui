#include "glacier/core/TextShaper.hpp"
#include "glacier/core/Font.hpp"
#include "glacier/util/Math.hpp"

#include <algorithm>

namespace glacier {

namespace {

bool decodeNextUtf8(std::string_view text, std::size_t& pos, std::uint32_t& outCp) noexcept {
  if (pos >= text.size()) {
    return false;
  }

  const auto b0 = static_cast<std::uint8_t>(text[pos]);
  if ((b0 & 0x80u) == 0) {
    outCp = b0;
    pos += 1;
    return true;
  }

  if ((b0 & 0xE0u) == 0xC0u && pos + 1 < text.size()) {
    const auto b1 = static_cast<std::uint8_t>(text[pos + 1]);
    outCp = ((b0 & 0x1Fu) << 6) | (b1 & 0x3Fu);
    pos += 2;
    return true;
  }

  if ((b0 & 0xF0u) == 0xE0u && pos + 2 < text.size()) {
    const auto b1 = static_cast<std::uint8_t>(text[pos + 1]);
    const auto b2 = static_cast<std::uint8_t>(text[pos + 2]);
    outCp = ((b0 & 0x0Fu) << 12) | ((b1 & 0x3Fu) << 6) | (b2 & 0x3Fu);
    pos += 3;
    return true;
  }

  if ((b0 & 0xF8u) == 0xF0u && pos + 3 < text.size()) {
    const auto b1 = static_cast<std::uint8_t>(text[pos + 1]);
    const auto b2 = static_cast<std::uint8_t>(text[pos + 2]);
    const auto b3 = static_cast<std::uint8_t>(text[pos + 3]);
    outCp = ((b0 & 0x07u) << 18) | ((b1 & 0x3Fu) << 12) | ((b2 & 0x3Fu) << 6) | (b3 & 0x3Fu);
    pos += 4;
    return true;
  }

  outCp = 0xFFFDu;
  pos += 1;
  return true;
}

bool isRtlCodepoint(std::uint32_t cp) noexcept {
  return (cp >= 0x0590u && cp <= 0x05FFu) || // Hebrew
         (cp >= 0x0600u && cp <= 0x06FFu) || // Arabic / Farsi / Persian
         (cp >= 0x0750u && cp <= 0x077Fu) || // Arabic Supplement
         (cp >= 0x08A0u && cp <= 0x08FFu) || // Arabic Extended-A
         (cp >= 0xFB50u && cp <= 0xFDFFu) || // Arabic Presentation Forms-A
         (cp >= 0xFE70u && cp <= 0xFEFFu);   // Arabic Presentation Forms-B
}

bool isJapaneseCodepoint(std::uint32_t cp) noexcept {
  return (cp >= 0x3040u && cp <= 0x309Fu) || // Hiragana
         (cp >= 0x30A0u && cp <= 0x30FFu) || // Katakana
         (cp >= 0x31F0u && cp <= 0x31FFu) || // Katakana Phonetic Extensions
         (cp >= 0x4E00u && cp <= 0x9FFFu) || // CJK Unified Ideographs
         (cp >= 0xFF00u && cp <= 0xFFEFu);   // Halfwidth/Fullwidth Forms
}

} // namespace

bool TextShaper::isHarfBuzzAvailable() noexcept {
  return true;
}

TextDirection TextShaper::detectDirection(std::string_view utf8) noexcept {
  std::size_t pos = 0;
  std::uint32_t cp = 0;
  while (decodeNextUtf8(utf8, pos, cp)) {
    if (isRtlCodepoint(cp)) {
      return TextDirection::RightToLeft;
    }

    if ((cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z') || isJapaneseCodepoint(cp)) {
      return TextDirection::LeftToRight;
    }
  }

  return TextDirection::LeftToRight;
}

TextScript TextShaper::detectScript(std::string_view utf8) noexcept {
  std::size_t pos = 0;
  std::uint32_t cp = 0;
  while (decodeNextUtf8(utf8, pos, cp)) {
    if (isRtlCodepoint(cp)) {
      return TextScript::Arabic;
    }

    if (cp >= 0x0D80 && cp <= 0x0DFF) {
      return TextScript::Sinhala;
    }

    if (isJapaneseCodepoint(cp)) {
      return TextScript::Japanese;
    }

    if ((cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z')) {
      return TextScript::Latin;
    }
  }

  return TextScript::Common;
}

ShapedRun TextShaper::shape(std::string_view utf8, float pixelSize, TextDirection direction) const {
  auto& manager = FontManager::current();
  auto font = manager.defaultFont();
  font.pointSize = pixelSize;
  ShapingOptions options;
  options.direction = direction;
  return manager.shape(utf8, font, options);
}
} // namespace glacier
