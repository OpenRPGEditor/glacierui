#include "glacier/core/TextShaper.hpp"
#include "glacier/core/Font.hpp"
#include <fribidi-bidi-types.h>
#include <hb.h>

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

} // namespace

bool TextShaper::isHarfBuzzAvailable() noexcept {
  return true;
}

TextDirection TextShaper::detectDirection(std::string_view utf8, TextDirection fallback) noexcept {
  std::size_t pos = 0;
  std::uint32_t code = 0;
  std::size_t isolates = 0;
  while (decodeNextUtf8(utf8, pos, code)) {
    // Unicode paragraph rules P2/P3 skip isolates, numbers and punctuation.
    const auto type = fribidi_get_bidi_type(code);
    if (type == FRIBIDI_TYPE_PDI) {
      if (isolates != 0) {
        --isolates;
      }
    } else if (FRIBIDI_IS_ISOLATE(type)) {
      ++isolates;
    } else if (isolates == 0 && FRIBIDI_IS_LETTER(type)) {
      return FRIBIDI_IS_RTL(type) ? TextDirection::RightToLeft : TextDirection::LeftToRight;
    }
  }

  return fallback;
}

TextScript TextShaper::detectScript(std::string_view utf8) noexcept {
  std::size_t pos = 0;
  std::uint32_t code = 0;
  while (decodeNextUtf8(utf8, pos, code)) {
    switch (hb_unicode_script(hb_unicode_funcs_get_default(), code)) {
    case HB_SCRIPT_ARABIC:
      return TextScript::Arabic;
    case HB_SCRIPT_HEBREW:
      return TextScript::Hebrew;
    case HB_SCRIPT_SINHALA:
      return TextScript::Sinhala;
    case HB_SCRIPT_HAN:
    case HB_SCRIPT_HIRAGANA:
    case HB_SCRIPT_KATAKANA:
      return TextScript::Japanese;
    case HB_SCRIPT_LATIN:
      return TextScript::Latin;
    default:
      break;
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
