#pragma once

#include "glacier/widgets/bars/ToolBar.hpp"

namespace glacier {

class ToolBarManager {
public:
  using Area = ToolBar::Area;
  ToolBarManager() = default;
  ToolBarManager(const ToolBarManager&) = delete;
  ToolBarManager& operator=(const ToolBarManager&) = delete;

  ToolBar& addToolBar(std::string name, Area area = Area::Top);
  bool removeToolBar(ToolBar& bar);

  [[nodiscard]] const std::vector<ToolBar*>& toolBars() const noexcept {
    return m_order;
  }

  [[nodiscard]] Rect layoutIn(Rect workspace);
  bool handleEvent(render::Renderer& renderer, const render::InputEvent& event);
  void pollFloatingEvents();
  void render(render::Renderer& renderer, const Theme& theme);
  void renderPreview(render::Renderer& renderer, const Theme& theme);
  void renderFloating(render::Renderer& renderer, const Theme& theme, bool present = true);
  void redock();

private:
  friend class ToolBar;

  struct Slot {
    ToolBar* bar;
    Rect bounds;
  };

  Rect arrange(const std::vector<ToolBar*>& order, std::vector<Slot>& slots, ToolBar* moving = nullptr, Area target = Area::None) const;
  bool preview(ToolBar& bar, Vec2 point);
  void commit(ToolBar& bar);

  std::vector<std::unique_ptr<ToolBar>> m_owned;
  std::vector<ToolBar*> m_order;
  Rect m_workspace{};
};
} // namespace glacier
