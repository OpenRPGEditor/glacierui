#pragma once

#include "glacier/widgets/core/Widget.hpp"

#include <string>
#include <string_view>

namespace glacier {

class Window : public Widget {
public:
  [[nodiscard]] std::string_view styleType() const noexcept override { return "Window"; }

  static constexpr float kTitleBarHeight = 28.0f;

  explicit Window(std::string title, Rect initialBounds = {40.0f, 40.0f, 480.0f, 360.0f}, Widget* parent = nullptr);

  [[nodiscard]] std::string_view title() const noexcept { return m_title; }

  void setTitle(std::string title) { m_title = std::move(title); }

  [[nodiscard]] bool isOpen() const noexcept { return m_open; }

  void setOpen(bool open) noexcept { m_open = open; }

  [[nodiscard]] Rect contentsRect() const noexcept override;
  void setGeometry(const Rect& rect) override;
  [[nodiscard]] Size sizeHint() const override;
  [[nodiscard]] Size minimumSizeHint() const override;

  void render(render::Renderer& renderer, const Theme& theme) override;

  Signal<> closed;

private:
  std::string m_title;
  bool m_open = true;
};

} // namespace glacier
