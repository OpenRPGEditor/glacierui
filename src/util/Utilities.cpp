#include "glacier/util/Utilities.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace glacier::util {

std::uint32_t hashString(std::string_view text, std::uint32_t seed) noexcept {
  // FNV-1a (Fowler, Noll and Vo).
  std::uint32_t hash = (seed == 0) ? 2166136261u : seed;
  for (const char rawChar : text) {
    hash ^= static_cast<std::uint32_t>(static_cast<unsigned char>(rawChar));
    hash *= 16777619u;
  }

  return hash;
}

std::uint32_t packColorABGR32(const Color& color) noexcept {
  return color.toABGR32();
}

Color unpackColorABGR32(std::uint32_t packed) noexcept {
  return Color::rgba(static_cast<float>((packed >> 0) & 0xFF) / 255.0f, static_cast<float>((packed >> 8) & 0xFF) / 255.0f, static_cast<float>((packed >> 16) & 0xFF) / 255.0f,
                     static_cast<float>((packed >> 24) & 0xFF) / 255.0f);
}

float colorRelativeLuminance(const Color& c) noexcept {
  const auto linearize = [](float v) noexcept {
    const float x = saturate(v);
    return (x <= 0.03928f) ? (x / 12.92f) : std::pow((x + 0.055f) / 1.055f, 2.4f);
  };

  return 0.2126f * linearize(c.r) + 0.7152f * linearize(c.g) + 0.0722f * linearize(c.b);
}

float colorContrastRatio(const Color& fg, const Color& bg) noexcept {
  const float l1 = colorRelativeLuminance(fg);
  const float l2 = colorRelativeLuminance(bg);
  return (max(l1, l2) + 0.05f) / (min(l1, l2) + 0.05f);
}

void colorRGBtoHSV(float r, float g, float b, float& outH, float& outS, float& outV) noexcept {
  // Alvy Ray Smith's HSV model, with hue measured in turns.
  outV = max(r, max(g, b));
  const float chroma = outV - min(r, min(g, b));
  outS = outV > 0.0f ? chroma / outV : 0.0f;
  outH = 0.0f;
  if (chroma > 0.0f) {
    const float sector = outV == r ? (g - b) / chroma : outV == g ? 2.0f + (b - r) / chroma : 4.0f + (r - g) / chroma;
    outH = sector / 6.0f;
    outH -= std::floor(outH);
  }
}

void colorHSVtoRGB(float h, float s, float v, float& outR, float& outG, float& outB) noexcept {
  const float hue = (h - std::floor(h)) * 6.0f;
  const auto channel = [=](float offset) {
    const float distance = util::abs(std::fmod(hue + offset, 6.0f) - 3.0f);
    return v * (1.0f - saturate(s) * saturate(2.0f - distance));
  };

  outR = channel(0.0f);
  outG = channel(4.0f);
  outB = channel(2.0f);
}

TextFilter::TextFilter(std::string pattern)
: m_pattern(std::move(pattern)) {}

void TextFilter::setPattern(std::string pattern) {
  m_pattern = std::move(pattern);
}

bool TextFilter::passFilter(std::string_view text) const {
  if (m_pattern.empty()) {
    return true;
  }

  auto lower = [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  };

  const auto it = std::search(text.begin(), text.end(), m_pattern.begin(), m_pattern.end(), [&](char a, char b) {
    return lower(static_cast<unsigned char>(a)) == lower(static_cast<unsigned char>(b));
  });

  return it != text.end();
}

} // namespace glacier::util
