#pragma once

#include "glacier/core/DiagnosticBag.hpp"
#include "glacier/core/TextShaper.hpp"
#include "glacier/core/Types.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace glacier {

enum class FontWeight : std::uint8_t {
  Regular,
  Medium,
  SemiBold,
  Bold,
};

// TTF hinting preference mirroring Qt's QFont::HintingPreference and FreeType
// load flags so TrueType/OpenType backends can apply full grid-fitted hinting.
enum class FontHinting : std::uint8_t {
  None,   // Unhinted outlines (FT_LOAD_NO_HINTING).
  Slight, // Light vertical hinting (FT_LOAD_TARGET_LIGHT).
  Normal, // Standard auto-hinting (FT_LOAD_TARGET_NORMAL).
  Full,   // Full grid-fitted TTF bytecode hinting (FT_LOAD_FORCE_AUTOHINT off / FT_LOAD_TARGET_NORMAL + grid-fit).
  Native, // Platform native font rasterizer hinting.
};

[[nodiscard]] constexpr std::string_view fontHintingName(FontHinting hinting) noexcept {
  switch (hinting) {
  case FontHinting::None:
    return "None";
  case FontHinting::Slight:
    return "Slight";
  case FontHinting::Normal:
    return "Normal";
  case FontHinting::Full:
    return "Full";
  case FontHinting::Native:
    return "Native";
  }

  return "Full";
}

struct FontDescriptor {
  std::string family = "Noto Sans";
  std::string assetPath = "assets/fonts/NotoSans-Regular.ttf";
  float pointSize = 15.0f;
  FontWeight weight = FontWeight::Regular;
  FontHinting hinting = FontHinting::Full;
  bool subpixelAA = true;
  bool italic = false;
  int faceIndex = 0;
  bool regularStyle = true;
  // Rasterize outlines at twice the device resolution before atlas insertion.
  bool supersample = false;
  bool operator==(const FontDescriptor&) const = default;
};

struct FontMetrics {
  float ascent;
  float descent;
  float lineHeight;
};

struct GlyphBitmap {
  int left = 0;
  int top = 0;
  unsigned width = 0;
  unsigned height = 0;
  std::vector<std::uint8_t> coverage;
};

struct ShapingOptions {
  TextDirection direction = TextDirection::Auto;
  std::string language;
  std::vector<std::string> features;
};

class FontManager {
public:
  static constexpr std::string_view skFlagshipFamily = "Noto Sans";
  static constexpr std::string_view skFlagshipPath = "assets/fonts/NotoSans-Regular.ttf";

  FontManager();
  ~FontManager();
  [[nodiscard]] static FontManager& current();

  [[nodiscard]] bool isValid() const noexcept;
  [[nodiscard]] const DiagnosticBag& diagnostics() const noexcept;

  [[nodiscard]] std::uint64_t metricsRevision() const noexcept {
    return m_metricsRevision;
  }

  [[nodiscard]] const FontDescriptor& defaultFont() const noexcept {
    return m_defaultFont;
  }

  bool setDefaultFont(FontDescriptor font);

  [[nodiscard]] FontHinting defaultHinting() const noexcept {
    return m_defaultFont.hinting;
  }

  void setDefaultHinting(FontHinting hinting);
  [[nodiscard]] static std::vector<FontDescriptor> systemFonts();
  bool registerSystemFont(std::string_view family);
  bool registerFont(FontDescriptor font);
  bool removeFamily(std::string_view family);

  [[nodiscard]] const std::vector<FontDescriptor>& registeredFonts() const noexcept {
    return m_fonts;
  }

  [[nodiscard]] const FontDescriptor* findFont(std::string_view family, FontWeight weight = FontWeight::Regular, bool italic = false) const noexcept;
  [[nodiscard]] bool defaultFontFileExists() const;
  bool setFallbackFamilies(std::vector<std::string> families);

  [[nodiscard]] const std::vector<std::string>& fallbackFamilies() const noexcept {
    return m_fallbacks;
  }

  // Invalid descriptors yield empty metrics, runs or bitmaps. Inspect diagnostics()
  // for the reason. An unsuccessful lookup leaves the current font usable.
  [[nodiscard]] FontMetrics metrics(const FontDescriptor& font) const;
  [[nodiscard]] ShapedRun shape(std::string_view text, const FontDescriptor& font, const ShapingOptions& options = {}) const;
  [[nodiscard]] ShapedRun shape(std::string_view text) const;
  [[nodiscard]] Size measureText(std::string_view text) const;
  [[nodiscard]] GlyphBitmap rasterize(const ShapedGlyph& glyph, const FontDescriptor& font) const;

private:
  struct Impl;
  std::unique_ptr<Impl> m_impl;
  std::uint64_t m_metricsRevision = 0;
  FontDescriptor m_defaultFont;
  std::vector<FontDescriptor> m_fonts;
  std::vector<std::string> m_fallbacks;
};

} // namespace glacier
