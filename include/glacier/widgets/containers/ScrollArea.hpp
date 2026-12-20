#pragma once

#include "glacier/widgets/core/Widget.hpp"

namespace glacier {

class ScrollArea : public Widget {
public:
  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "ScrollArea";
  }

  explicit ScrollArea(Widget* parent = nullptr);

  void setContentWidget(Widget* content) noexcept;

  [[nodiscard]] Widget* contentWidget() const noexcept {
    return m_content;
  }

  [[nodiscard]] float scrollOffsetY() const noexcept {
    return m_scrollOffsetY;
  }

  void setAutoHideScrollBar(bool enabled) {
    m_autoHide = enabled;
    updateContentGeometry();
  }

  [[nodiscard]] bool autoHideScrollBar() const noexcept {
    return m_autoHide;
  }

  void setScrollOffsetY(float offset);
  [[nodiscard]] float maxScrollY() const noexcept;
  [[nodiscard]] Rect scrollbarTrackRect() const noexcept;
  [[nodiscard]] Rect scrollbarThumbRect() const noexcept;
  bool handleWheel(float deltaY, const Vec2& mousePos);

  void setGeometry(const Rect& rect) override;
  void render(render::Renderer& renderer, const Theme& theme) override;

private:
  void updateContentGeometry();

  bool m_autoHide = true;
  Widget* m_content = nullptr;
  float m_scrollOffsetY = 0.0f;
};

} // namespace glacier
