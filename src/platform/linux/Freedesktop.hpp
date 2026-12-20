#pragma once
#include "../Desktop.hpp"
#include <optional>

namespace glacier::platform {
class Freedesktop : public Desktop {
public:
  Theme theme() const override;
  DialogButtonMetrics dialogButtons() const override;

protected:
  struct Appearance {
    std::optional<bool> dark;
    std::optional<Color> accent;
  };

  virtual void completeAppearance(Appearance&) const {}

  virtual std::optional<Theme> palette(const Theme& fallback) const;
  static Appearance portalAppearance();
};

class GnomeDesktop final : public Freedesktop {
  DialogButtonMetrics dialogButtons() const override;
  void completeAppearance(Appearance& appearance) const override;
};

class PlasmaDesktop final : public Freedesktop {
  DialogButtonMetrics dialogButtons() const override;
  std::optional<Theme> palette(const Theme& fallback) const override;
};
} // namespace glacier::platform
