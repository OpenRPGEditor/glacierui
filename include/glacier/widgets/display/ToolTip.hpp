#pragma once

#include "glacier/widgets/core/Widget.hpp"

#include <chrono>

namespace glacier {

// One overlay per window. Forward events, then track visible roots in paint order
// each frame and render the overlay last. No widget pointers survive the frame.
class ToolTip {
public:
  void setDelay(std::chrono::milliseconds delay) noexcept {
    m_delay = delay;
  }

  void handleEvent(const render::InputEvent& event);
  void cancel() noexcept;
  void track(const Widget& root);
  void render(render::Renderer& renderer, const Theme& theme, Rect viewport, FrameClock::time_point now = FrameClock::now());

  [[nodiscard]] bool isVisible() const noexcept {
    return m_bounds.width > 0;
  }

  [[nodiscard]] Rect geometry() const noexcept {
    return m_bounds;
  }

private:
  std::optional<Vec2> m_pointer;
  bool m_dragging{};
  std::chrono::milliseconds m_delay{550};
  FrameClock::time_point m_start{};
  Rect m_bounds{};
  std::uint64_t m_target{};
  std::uint64_t m_candidate{};
  std::string m_text;
  std::string m_hint;
};

} // namespace glacier
