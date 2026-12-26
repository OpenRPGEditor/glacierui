#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace glacier {

enum class TextDirection : std::uint8_t {
  Auto,
  LeftToRight,
  RightToLeft,
};

enum class TextScript : std::uint8_t {
  Unknown,
  Latin,
  Arabic,   // Covers Farsi / Persian / Arabic scripts.
  Japanese, // Covers Hiragana, Katakana, and CJK ideographs.
  Common,
  Sinhala,
  Hebrew,
};

struct ShapedGlyph {
  std::uint32_t glyphId = 0;
  std::uint32_t cluster = 0;
  float xAdvance = 0.0f;
  float yAdvance = 0.0f;
  float xOffset = 0.0f;
  float yOffset = 0.0f;
  std::uint32_t faceId = 0;
};

struct ShapedRun {
  std::vector<ShapedGlyph> glyphs;
  TextDirection direction = TextDirection::LeftToRight;
  TextScript script = TextScript::Latin;
  float totalAdvance = 0.0f;
  float ascent = 0.0f;
  float height = 0.0f;
  bool usedHarfBuzz = false;

  // Logical UTF-8 offsets where the resolved level changes. A run with
  // only its paragraph level needs no extra storage per glyph.
  struct Embedding {
    std::uint32_t cluster;
    std::uint8_t level;
  };

  std::vector<Embedding> embeddings;
};

[[nodiscard]] constexpr std::string_view textDirectionName(TextDirection dir) noexcept {
  switch (dir) {
  case TextDirection::Auto:
    return "Auto";
  case TextDirection::LeftToRight:
    return "LTR";
  case TextDirection::RightToLeft:
    return "RTL";
  }

  return "LTR";
}

[[nodiscard]] constexpr std::string_view textScriptName(TextScript script) noexcept {
  switch (script) {
  case TextScript::Unknown:
    return "Unknown";
  case TextScript::Latin:
    return "Latin";
  case TextScript::Arabic:
    return "Arabic/Farsi";
  case TextScript::Japanese:
    return "Japanese";
  case TextScript::Sinhala:
    return "Sinhala";
  case TextScript::Hebrew:
    return "Hebrew";
  case TextScript::Common:
    return "Common";
  }

  return "Latin";
}

class TextShaper {
public:
  TextShaper() = default;

  [[nodiscard]] static bool isHarfBuzzAvailable() noexcept;
  [[nodiscard]] static TextDirection detectDirection(std::string_view utf8, TextDirection fallback = TextDirection::LeftToRight) noexcept;
  [[nodiscard]] static TextScript detectScript(std::string_view utf8) noexcept;

  [[nodiscard]] ShapedRun shape(std::string_view utf8, float pixelSize = 15.0f, TextDirection direction = TextDirection::Auto) const;
};

} // namespace glacier
