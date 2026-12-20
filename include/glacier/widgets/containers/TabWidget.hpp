#pragma once

#include "glacier/widgets/core/Widget.hpp"

#include <string>
#include <vector>

namespace glacier {

class TabWidget : public Widget {
public:
  [[nodiscard]] std::string_view styleType() const noexcept override { return "TabWidget"; }

  static constexpr float kTabBarHeight = 32.0f;

  explicit TabWidget(Widget* parent = nullptr);

  int addTab(Widget* page, std::string title);
  void setCurrentIndex(int index);

  [[nodiscard]] int currentIndex() const noexcept { return m_currentIndex; }

  [[nodiscard]] int count() const noexcept { return static_cast<int>(m_tabs.size()); }

  [[nodiscard]] Rect tabRect(int index) const noexcept;
  [[nodiscard]] int tabAt(const Vec2& pos) const noexcept;

  void render(render::Renderer& renderer, const Theme& theme) override;
  [[nodiscard]] Size sizeHint() const override;

  Signal<int> currentChanged;

private:
  Transition<Vec2> m_indicator;
  float m_previousWidth = 0.f;

  struct Tab {
    Widget* page = nullptr;
    std::string title;
  };

  std::vector<Tab> m_tabs;
  int m_currentIndex = 0;
};

} // namespace glacier
