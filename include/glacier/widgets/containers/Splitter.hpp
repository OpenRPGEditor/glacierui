#pragma once

#include "glacier/widgets/core/Widget.hpp"

#include <optional>

namespace glacier {

class Splitter : public Widget {
public:
  enum class Side {
    First,
    Second
  };

  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "Splitter";
  }

  explicit Splitter(Orientation orientation = Orientation::Horizontal, Widget* parent = nullptr);

  void setWidgets(Widget* first, Widget* second) noexcept;
  void setRatio(float ratio) noexcept;

  // Collapsing keeps the expanded ratio and restores the pane's prior visibility.
  void setCollapsed(Side side, bool collapsed = true) noexcept;

  void toggle(Side side) noexcept {
    setCollapsed(side, !isCollapsed(side));
  }

  void restore() noexcept;

  [[nodiscard]] bool isCollapsed(Side side) const noexcept {
    return m_collapsed == side;
  }

  [[nodiscard]] Rect gripRect(Side side) const noexcept;

  [[nodiscard]] float ratio() const noexcept {
    return m_ratio;
  }

  [[nodiscard]] Orientation orientation() const noexcept {
    return m_orientation;
  }

  [[nodiscard]] Rect handleRect() const noexcept;

  [[nodiscard]] bool isDragging() const noexcept {
    return m_dragging;
  }

  bool handleMouseDown(const Vec2& p);
  bool handleMouseMove(const Vec2& p);
  void handleMouseUp() noexcept;

  void setGeometry(const Rect& rect) override;
  void render(render::Renderer& renderer, const Theme& theme) override;

private:
  static constexpr float skHandleSize = 10.0f;
  [[nodiscard]] std::optional<Side> gripAt(const Vec2& point) const noexcept;

  [[nodiscard]] Widget* pane(Side side) const noexcept {
    return side == Side::First ? m_first : m_second;
  }

  float m_dragOffset = 0.0f;
  std::optional<Side> m_collapsed;
  std::optional<Side> m_hotGrip;
  bool m_wasVisible = true;

  void applySplitLayout();

  Orientation m_orientation = Orientation::Horizontal;
  Widget* m_first = nullptr;
  Widget* m_second = nullptr;
  float m_ratio = 0.5f;
  Transition<float> m_gripFade;
  bool m_dragging = false;
};

} // namespace glacier
