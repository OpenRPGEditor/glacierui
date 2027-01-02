#pragma once

#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/widgets/core/Widget.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace glacier::dock {

enum class DockArea : std::uint8_t {
  None = 0,
  Left = 1 << 0,
  Right = 1 << 1,
  Top = 1 << 2,
  Bottom = 1 << 3,
  Center = 1 << 4,
  Floating = 1 << 5,
  AllAreas = Left | Right | Top | Bottom | Center | Floating,
};

[[nodiscard]] constexpr bool areaAllowed(DockArea mask, DockArea area) noexcept {
  return (static_cast<std::uint8_t>(mask) & static_cast<std::uint8_t>(area)) != 0;
}

class DockWidget : public Widget {
public:
  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "DockWidget";
  }

  static constexpr float skHeaderHeight = 24.0f;

  explicit DockWidget(std::string title, Widget* parent = nullptr);

  [[nodiscard]] std::string_view title() const noexcept {
    return m_title;
  }

  void setTitle(std::string title) {
    m_title = std::move(title);
  }

  void setContentWidget(Widget* content) noexcept {
    m_content = content;
  }

  [[nodiscard]] Widget* contentWidget() const noexcept {
    return m_content;
  }

  // Insets are physical edges of the dock body below the header.
  void setContentMargins(Margins margins) noexcept;

  [[nodiscard]] Margins contentMargins() const noexcept {
    return m_contentMargins;
  }

  [[nodiscard]] DockArea area() const noexcept {
    return m_area;
  }

  void setArea(DockArea area);

  [[nodiscard]] DockArea allowedAreas() const noexcept {
    return m_allowedAreas;
  }

  void setAllowedAreas(DockArea mask) noexcept {
    m_allowedAreas = mask;
  }

  [[nodiscard]] bool isFloating() const noexcept {
    return m_area == DockArea::Floating;
  }

  [[nodiscard]] bool isMinimized() const noexcept {
    return m_minimized;
  }

  [[nodiscard]] Rect minimizeButtonRect(const Rect& bounds) const noexcept;

  void setFloatingBounds(const Rect& bounds) noexcept {
    m_floatingBounds = bounds;
  }

  [[nodiscard]] const Rect& floatingBounds() const noexcept {
    return m_floatingBounds;
  }

  [[nodiscard]] Rect headerRect(const Rect& bounds) const noexcept;
  [[nodiscard]] Rect contentRectFor(const Rect& bounds) const noexcept;

  void renderInBounds(render::Renderer& renderer, const Theme& theme, const Rect& bounds, bool drawWindowFrame = true);
  void render(render::Renderer& renderer, const Theme& theme) override;

  Signal<DockArea> dockLocationChanged;
  Signal<bool> floatingChanged;

private:
  friend class DockManager;
  bool m_minimized{};
  bool m_hoverMinimize{};
  std::string m_title;
  Widget* m_content = nullptr;
  DockArea m_area = DockArea::Left;
  DockArea m_allowedAreas = DockArea::AllAreas;
  Margins m_contentMargins{Margins::uniform(StyleMetrics{}.framePaddingY)};
  Rect m_floatingBounds{120.0f, 120.0f, 340.0f, 280.0f};
};

} // namespace glacier::dock
