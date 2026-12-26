#pragma once

#include "glacier/core/Action.hpp"
#include "glacier/widgets/core/Widget.hpp"

#include "glacier/dock/DockWidget.hpp"
#include <initializer_list>
#include <vector>

namespace glacier {

class ToolBar : public Widget {
public:
  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "ToolBar";
  }

  explicit ToolBar(Widget* parent = nullptr)
  : Widget(parent, "ToolBar") {}

  static constexpr float DEFAULT_BUTTON_SIZE = 32.f;
  void setButtonSize(float size) noexcept;

  [[nodiscard]] float buttonSize() const noexcept {
    return m_buttonSize;
  }

  void setIconOnly(bool icons) noexcept {
    m_iconOnly = icons;
  }

  void addAction(Action* action) {
    m_items.push_back(action);
  }

  void removeAction(Action* action) {
    if (action && std::erase(m_items, action)) {
      clearHover();
    }
  }

#if GLACIER_DEV_LAYOUTS
  [[nodiscard]] Rect localBounds(const Action& action) const;

  void setLocalBounds(std::vector<Rect> bounds) {
    m_bounds = std::move(bounds);
  }
#endif
  void addSeparator() {
    m_items.push_back(nullptr);
  }

  [[nodiscard]] const std::vector<Action*>& items() const noexcept {
    return m_items;
  }

  [[nodiscard]] const Action* actionAt(Vec2 point) const {
    const int index = itemAt(point);
    return index >= 0 ? m_items[index] : nullptr;
  }

  bool handleClick(const Vec2& pos);
  bool handleMouseMove(const Vec2& pos);

  void clearHover() noexcept {
    m_hoveredIndex = -1;
    m_gripHovered = false;
  }

  [[nodiscard]] Size sizeHint() const override;
  using Area = dock::DockArea;
  void setAllowedAreas(std::initializer_list<Area> areas);

  [[nodiscard]] Area dockArea() const noexcept {
    return m_area;
  }

  bool setDockArea(Area area);
  [[nodiscard]] Rect layoutIn(Rect workspace);

  void setMovable(bool movable) {
    m_movable = movable;
    if (!movable) {
      redock();
    }
  }

  [[nodiscard]] bool isFloating() const noexcept {
    return bool(m_window);
  }

  [[nodiscard]] render::RenderWindow* floatingWindow() const noexcept {
    return m_window.get();
  }

  bool floatAt(render::Renderer& renderer, Vec2 position);
  void redock();
  bool handleEvent(render::Renderer& renderer, const render::InputEvent& event);
  void pollFloatingEvents();
  void renderPreview(render::Renderer& renderer, const Theme& theme);

  [[nodiscard]] Rect dropPreview() const noexcept {
    return m_preview;
  }

  void renderFloating(render::Renderer& renderer, const Theme& theme, bool present = true);
  void setGeometry(const Rect& rect) override;
  void render(render::Renderer& renderer, const Theme& theme) override;
  Signal<bool> floatingChanged;

protected:
  void paint(render::Renderer& renderer, const Theme& theme) override;

private:
  friend class ToolBarManager;
  class ToolBarManager* m_manager = nullptr;
  size_t m_insertIndex = 0;
  float m_buttonSize = DEFAULT_BUTTON_SIZE;
  [[nodiscard]] float buttonWidth(const Action& action) const;

  [[nodiscard]] Size iconSize() const {
    return {m_buttonSize * .625f, m_buttonSize * .625f};
  }

  bool m_iconOnly = false;
  bool m_movable = true;
  Area m_area = Area::Top;
  Area m_target = Area::None;
  Area m_allowed = Area::AllAreas;
  Rect m_workspace{};
  Rect strip(Area area) const;
  bool vertical() const;
  Rect nextItem(float& cursor, const Action* action) const;
  int itemAt(Vec2 pos) const;
  Transition<float> m_gripFade;
  bool m_gripHovered{};
  bool m_dragging = false;
  Vec2 m_press{};
  Vec2 m_offset{};
  Vec2 m_origin{};
  Vec2 m_units{1, 1};
  Rect m_preview{};
  bool m_paintPreview = false;
  void previewAt(Vec2 position);
  void cancelDrag();
  void releaseDrag(render::Renderer& renderer);
  Rect m_docked{};
  std::unique_ptr<render::RenderWindow> m_window;
  void updateFloatingGeometry();
#if GLACIER_DEV_LAYOUTS
  std::vector<Rect> m_bounds;
#endif
  std::vector<Action*> m_items;
  int m_hoveredIndex = -1;
};

} // namespace glacier
