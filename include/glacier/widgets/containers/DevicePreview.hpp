#pragma once

#include "glacier/core/Device.hpp"
#include "glacier/core/DiagnosticBag.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/DisplayMetrics.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <utility>

namespace glacier {

// Keep simulated display sizes out of the host swapchain and input backend.
class DevicePreview {
public:
  struct Profile {
    LayoutDevice device;
    std::string platform;
    std::uint32_t width;
    std::uint32_t height;
    float density;
  };

  [[nodiscard]] bool setProfile(const Profile& profile) {
    const auto pixels = [&](std::uint32_t size) {
      return std::round(static_cast<double>(size) * profile.density);
    };
    const auto width = pixels(profile.width);
    const auto height = pixels(profile.height);
    constexpr auto limit = std::numeric_limits<std::uint32_t>::max();
    if (!std::isfinite(profile.density) || width < 1 || height < 1 || width > limit || height > limit) {
      return false;
    }

    m_display = render::DisplayMetrics::computeFromPlatform(profile.width, profile.height, static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height), profile.density, profile.density,
                                                            render::PlatformKind::Headless);
    m_display.device = profile.device;
    m_platform = profile.platform;
    return true;
  }

  void followWindow(const render::DisplayMetrics& metrics, std::string_view platform) {
    m_display = metrics;
    m_platform = platform;
  }

  [[nodiscard]] const render::DisplayMetrics& displayMetrics() const noexcept {
    return m_display;
  }

  [[nodiscard]] bool load(JsonLayout& form, std::string_view name, DiagnosticBag& diagnostics, const DeviceVariants<LayoutMetrics>& sizes = {}) const {
    if (!form.loadFile(name, m_platform, diagnostics, sizes.forDevice(m_display.device))) {
      return false;
    }

    resize(form);
    return true;
  }

  void rotate(JsonLayout& form) {
    std::swap(m_display.logicalWidth, m_display.logicalHeight);
    std::swap(m_display.pixelWidth, m_display.pixelHeight);
    resize(form);
  }

private:
  void resize(JsonLayout& form) const {
    auto rect = form.geometry();
    rect.width = m_display.logicalViewportWidth();
    rect.height = m_display.logicalViewportHeight();
    form.setGeometry(rect);
  }

  render::DisplayMetrics m_display;
  std::string m_platform;
};
} // namespace glacier
