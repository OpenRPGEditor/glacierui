#pragma once
#include "glacier/core/Transition.hpp"
#include "glacier/render/platform/RenderWindow.hpp"

#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/views/ViewScrollBar.hpp"

#include <optional>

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
  // Deliver motion and release even outside the viewport during a drag.
  bool handleScrollBarEvent(const render::InputEvent& event);
  bool handleWheel(float deltaY);
  bool handleWheel(float deltaY, const Vec2& mousePos);

  void setGeometry(const Rect& rect) override;
  void render(render::Renderer& renderer, const Theme& theme) override;

private:
  [[nodiscard]] Rect trackRect(float maximum) const noexcept;
  [[nodiscard]] Rect thumbRect(Rect track, float maximum) const noexcept;
  [[nodiscard]] bool containsPointer(Vec2 point) const noexcept;
  void clearInteraction() noexcept;
  float updateContentGeometry();

  bool m_autoHide = true;
  bool m_contentRtl{};
  Widget* m_content = nullptr;
  float m_scrollOffsetY = 0.0f;
  detail::ViewScrollBar m_scroll;
  std::optional<Vec2> m_pointer;
  Transition<float> m_fade;
  float m_expansion{};
};

} // namespace glacier
