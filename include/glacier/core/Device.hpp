#pragma once

#include <cstdint>
#include <optional>

namespace glacier {

enum class ViewportOrientation : std::uint8_t {
  Landscape,
  Portrait,
};

enum class LayoutDevice : std::uint8_t {
  Desktop,
  Tablet,
  Phone,
};

// The host can select layouts and sizing independently with the same device profile.
template <typename Source>
struct DeviceVariants {
  Source fallback;
  std::optional<Source> desktop{};
  std::optional<Source> tablet{};
  std::optional<Source> phone{};

  [[nodiscard]] const Source& forDevice(LayoutDevice device) const noexcept {
    switch (device) {
    case LayoutDevice::Desktop:
      return desktop ? *desktop : fallback;
    case LayoutDevice::Tablet:
      return tablet ? *tablet : fallback;
    case LayoutDevice::Phone:
      return phone ? *phone : fallback;
    }

    return fallback;
  }
};

} // namespace glacier
