#pragma once

#include "glacier/render/Renderer.hpp"

#include <deque>
#include <string>

namespace glacier {
class Toasts {
public:
  enum class Kind {
    Info,
    Success,
    Warning,
    Error
  };

  using Clock = FrameClock;
  void post(Kind kind, std::string message, Clock::time_point now = Clock::now());
  bool handle(const render::InputEvent& event);
  void render(render::Renderer& renderer, const Theme& theme, Rect area);

  [[nodiscard]] size_t size() const noexcept {
    return m_messages.size();
  }

private:
  struct Message {
    Kind kind;
    std::string text;
    Clock::time_point start;
    Clock::time_point last;
    Rect bounds{};
    Rect close{};
    bool pressed = false;
  };

  std::deque<Message> m_messages;
  Vec2 m_pointer{-1, -1};
  bool m_capture = false;
};
} // namespace glacier
