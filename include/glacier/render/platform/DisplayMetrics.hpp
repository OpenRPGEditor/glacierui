#pragma once

#include "glacier/core/Device.hpp"
#include "glacier/util/Math.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>

#include "glacier/core/Types.hpp"

namespace glacier::render {

enum class PlatformKind : std::uint8_t {
  Unknown,
  Headless,
  Windows,
  MacOS,
  Wayland,
  X11,
};

enum class HiDpiMode : std::uint8_t {
  Auto,             // Platform-aware policy handling macOS/Wayland/X11/Windows quirks.
  PixelDensityOnly, // Scale purely by backing-store pixel density (Retina-style).
  DisplayScaleOnly, // Scale purely by OS display/content scale (Win32/X11-style).
  PhysicalPixels,   // Disable logical scaling; work 1:1 in physical framebuffer pixels.
};

[[nodiscard]] constexpr std::string_view platformKindName(PlatformKind platform) noexcept {
  switch (platform) {
  case PlatformKind::Unknown:
    return "Unknown";
  case PlatformKind::Headless:
    return "Headless";
  case PlatformKind::Windows:
    return "Windows";
  case PlatformKind::MacOS:
    return "macOS";
  case PlatformKind::Wayland:
    return "Wayland";
  case PlatformKind::X11:
    return "X11";
  }

  return "Unknown";
}

// Backend-agnostic Hi-DPI display & surface metrics. Any windowing backend
// (SDL3, GLFW, Win32, Cocoa, Wayland, X11, or custom) populates this struct via
// computeFromPlatform() so layout, hit-testing, and crisp rendering stay unified.
struct DisplayMetrics {
  std::uint32_t logicalWidth = 1280;
  std::uint32_t logicalHeight = 720;
  std::uint32_t pixelWidth = 1280;
  std::uint32_t pixelHeight = 720;
  float pixelDensity = 1.0f; // Backing pixels per logical window unit (e.g. 2.0 on macOS Retina).
  float displayScale = 1.0f; // OS content/UI scale factor (e.g. 1.5 on Windows 150% or X11 DPI).
  float userScale = 1.0f;    // User-specified UI zoom multiplier (clamped to [0.25, 8.0]).
  PlatformKind platform = PlatformKind::Headless;
  HiDpiMode mode = HiDpiMode::Auto;
  LayoutDevice device = LayoutDevice::Desktop;

  [[nodiscard]] constexpr ViewportOrientation orientation() const noexcept {
    return logicalWidth >= logicalHeight ? ViewportOrientation::Landscape : ViewportOrientation::Portrait;
  }

  [[nodiscard]] static constexpr DisplayMetrics computeFromPlatform(std::uint32_t logicalW, std::uint32_t logicalH, std::uint32_t pixelW, std::uint32_t pixelH, float density, float contentScale,
                                                                    PlatformKind plat, HiDpiMode hiDpiMode = HiDpiMode::Auto, float customUserScale = 1.0f) noexcept {
    const float safeDensity = (density > 0.0f) ? density : 1.0f;
    const float safeScale = (contentScale > 0.0f) ? contentScale : 1.0f;
    const float safeUser = util::clamp(customUserScale > 0.0f ? customUserScale : 1.0f, 0.25f, 8.0f);
    const std::uint32_t safeLogW = (logicalW > 0) ? logicalW : 1u;
    const std::uint32_t safeLogH = (logicalH > 0) ? logicalH : 1u;
    const std::uint32_t safePixW = (pixelW > 0) ? pixelW : safeLogW;
    const std::uint32_t safePixH = (pixelH > 0) ? pixelH : safeLogH;

    return DisplayMetrics{
        .logicalWidth = safeLogW,
        .logicalHeight = safeLogH,
        .pixelWidth = safePixW,
        .pixelHeight = safePixH,
        .pixelDensity = safeDensity,
        .displayScale = safeScale,
        .userScale = safeUser,
        .platform = plat,
        .mode = hiDpiMode,
    };
  }

  // Unified logical-to-UI scale accounting for per-platform conventions:
  // - macOS (Cocoa): backing store pixelDensity (e.g. 2.0) governs Retina sharpness;
  //   displayScale is usually 1.0 or matches effective UI zoom.
  // - Wayland: compositor supplies fractional/integer scale via displayScale & pixelDensity.
  // - X11: pixelDensity is typically 1.0 while Xft.dpi/desktop scaling drives displayScale.
  // - Windows: Per-Monitor DPI v2 drives displayScale while pixelDensity is commonly 1.0.
  [[nodiscard]] constexpr float platformContentScale() const noexcept {
    switch (mode) {
    case HiDpiMode::PhysicalPixels:
      return 1.0f;
    case HiDpiMode::PixelDensityOnly:
      return pixelDensity;
    case HiDpiMode::DisplayScaleOnly:
      return displayScale;
    case HiDpiMode::Auto:
      break;
    }

    switch (platform) {
    case PlatformKind::MacOS:
      return util::max(pixelDensity, displayScale);
    case PlatformKind::Wayland:
      return util::max(pixelDensity, displayScale);
    case PlatformKind::X11:
    case PlatformKind::Windows:
      return (pixelDensity > 1.001f) ? (pixelDensity * displayScale) : displayScale;
    case PlatformKind::Headless:
    case PlatformKind::Unknown:
      return util::max(pixelDensity, displayScale);
    }

    return 1.0f;
  }

  [[nodiscard]] constexpr float effectiveContentScale() const noexcept {
    const float safeUser = util::clamp(userScale > 0.0f ? userScale : 1.0f, 0.25f, 8.0f);
    return platformContentScale() * safeUser;
  }

  // Transform applied by rendering backends (such as SDL_SetRenderScale).
  // Respects HiDpiMode switching and user-specified UI scaling uniformly.
  [[nodiscard]] constexpr Vec2 effectiveRenderScale() const noexcept {
    const float safeUser = util::clamp(userScale > 0.0f ? userScale : 1.0f, 0.25f, 8.0f);
    if (mode == HiDpiMode::Auto && (platform == PlatformKind::MacOS || platform == PlatformKind::Wayland)) {
      const Vec2 fb = framebufferScale();
      return {fb.x * safeUser, fb.y * safeUser};
    }

    const float s = platformContentScale() * safeUser;
    return {s, s};
  }

  [[nodiscard]] constexpr float logicalViewportWidth() const noexcept {
    const Vec2 rs = effectiveRenderScale();
    return (rs.x > 0.0f) ? (static_cast<float>(pixelWidth) / rs.x) : static_cast<float>(logicalWidth);
  }

  [[nodiscard]] constexpr float logicalViewportHeight() const noexcept {
    const Vec2 rs = effectiveRenderScale();
    return (rs.y > 0.0f) ? (static_cast<float>(pixelHeight) / rs.y) : static_cast<float>(logicalHeight);
  }

  [[nodiscard]] constexpr Vec2 framebufferScale() const noexcept {
    return {
        static_cast<float>(pixelWidth) / static_cast<float>(logicalWidth),
        static_cast<float>(pixelHeight) / static_cast<float>(logicalHeight),
    };
  }

  [[nodiscard]] constexpr Vec2 logicalToPixel(const Vec2& point) const noexcept {
    const Vec2 scale = framebufferScale();
    return {point.x * scale.x, point.y * scale.y};
  }

  [[nodiscard]] constexpr Vec2 pixelToLogical(const Vec2& point) const noexcept {
    const Vec2 scale = framebufferScale();
    return {
        (scale.x > 0.0f) ? (point.x / scale.x) : point.x,
        (scale.y > 0.0f) ? (point.y / scale.y) : point.y,
    };
  }

  [[nodiscard]] constexpr Rect logicalToPixel(const Rect& rect) const noexcept {
    const Vec2 scale = framebufferScale();
    return {rect.x * scale.x, rect.y * scale.y, rect.width * scale.x, rect.height * scale.y};
  }

  [[nodiscard]] constexpr Rect pixelToLogical(const Rect& rect) const noexcept {
    const Vec2 scale = framebufferScale();
    const float invX = (scale.x > 0.0f) ? (1.0f / scale.x) : 1.0f;
    const float invY = (scale.y > 0.0f) ? (1.0f / scale.y) : 1.0f;
    return {rect.x * invX, rect.y * invY, rect.width * invX, rect.height * invY};
  }

  // Snap a logical coordinate onto the nearest physical pixel center/boundary
  // for crisp 1px borders and bitmap glyphs at any DPI scale.
  [[nodiscard]] float quantizeToPixel(float logicalCoord) const noexcept {
    const float scale = util::max(1.0f, effectiveContentScale());
    return std::round(logicalCoord * scale) / scale;
  }

  [[nodiscard]] constexpr bool operator==(const DisplayMetrics& rhs) const noexcept = default;
};

} // namespace glacier::render
