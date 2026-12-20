#pragma once

#include "glacier/widgets/core/Widget.hpp"

namespace glacier {

class Splitter : public Widget {
public:
  [[nodiscard]] std::string_view styleType() const noexcept override { return "Splitter"; }

  explicit Splitter(Orientation orientation = Orientation::Horizontal, Widget* parent = nullptr);

  void setWidgets(Widget* first, Widget* second) noexcept;
  void setRatio(float ratio) noexcept;

  [[nodiscard]] float ratio() const noexcept { return m_ratio; }

  [[nodiscard]] Orientation orientation() const noexcept { return m_orientation; }

  [[nodiscard]] Rect handleRect() const noexcept;

  [[nodiscard]] bool isDragging() const noexcept { return m_dragging; }

  bool handleMouseDown(const Vec2& p);
  bool handleMouseMove(const Vec2& p);
  void handleMouseUp() noexcept;

  void setGeometry(const Rect& rect) override;
  void render(render::Renderer& renderer, const Theme& theme) override;

private:
  static constexpr float kHandleSize = 6.0f;
  void applySplitLayout();

  Orientation m_orientation = Orientation::Horizontal;
  Widget* m_first = nullptr;
  Widget* m_second = nullptr;
  float m_ratio = 0.5f;
  bool m_dragging = false;
};

} // namespace glacier
