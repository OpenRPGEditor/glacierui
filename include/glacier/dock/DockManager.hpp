#pragma once

#include "glacier/core/Object.hpp"
#include "glacier/core/Settings.hpp"
#include "glacier/core/Signal.hpp"
#include "glacier/dock/DockWidget.hpp"
#include "glacier/dock/WindowManager.hpp"
#include "glacier/render/Renderer.hpp"

#include <functional>
#include <map>
#include <optional>
#include <unordered_map>
#include <vector>

namespace glacier::dock {

// Multi-zone docking layout manager with native OS floating windows backed by
// WindowManager, per-window rendering, event routing, and layout serialization.
class DockManager : public Object {
public:
  explicit DockManager(Object* parent = nullptr)
  : Object(parent, "DockManager") {}

  explicit DockManager(WindowManager* windowManager, Object* parent = nullptr);
  ~DockManager() override;

  void setWindowManager(WindowManager* windowManager);

  [[nodiscard]] WindowManager* windowManager() const noexcept {
    return m_windowManager;
  }

  void setFloatingWindowBorders(bool enabled);

  [[nodiscard]] bool floatingWindowBorders() const noexcept {
    return m_floatingBorders;
  }

  void setCentralWidget(Widget* central);

  [[nodiscard]] Widget* centralWidget() const noexcept {
    return m_centralWidget;
  }

  void addDockWidget(DockWidget* dock, DockArea area);
  void floatDockWidget(DockWidget* dock, const Rect& bounds, WindowManager* windowManager = nullptr);
  void redockWidget(DockWidget* dock, DockArea area);

  void removeDockWidget(DockWidget* dock);
  bool splitDockWidget(DockWidget* target, DockWidget* dock, DockArea side, float fraction = .5f);
  bool tabifyDockWidget(DockWidget* target, DockWidget* dock);
  // Select a tab without transferring keyboard focus or detaching a panel.
  bool selectDockTab(DockWidget* dock);

  // Reveal the panel and focus its content. Native focus is a request to the
  // window manager and may be declined independently of logical activation.
  bool activateDockWidget(DockWidget* dock);
  bool setDockMinimized(DockWidget* dock, bool minimized);

  [[nodiscard]] Rect restoreStripRect() const noexcept {
    return m_restoreStrip;
  }

  [[nodiscard]] Rect restoreButtonRect(const DockWidget* dock) const noexcept;
  [[nodiscard]] bool isDockActive(const DockWidget* dock) const;
  // Events use the source window's logical rendering coordinates.
  bool handleEvent(const render::InputEvent& event, DockWidget* source = nullptr);
  void cancelDrag();

  [[nodiscard]] Rect dropPreview() const noexcept {
    return m_preview;
  }

  [[nodiscard]] bool isDragging() const noexcept {
    return m_dragging;
  }

  void setLeftRatio(float ratio) noexcept;
  void setRightRatio(float ratio) noexcept;
  void setBottomRatio(float ratio) noexcept;
  void setTopRatio(float ratio) noexcept;

  [[nodiscard]] float leftRatio() const noexcept {
    return m_leftRatio;
  }

  [[nodiscard]] float rightRatio() const noexcept {
    return m_rightRatio;
  }

  [[nodiscard]] float topRatio() const noexcept {
    return m_topRatio;
  }

  [[nodiscard]] float bottomRatio() const noexcept {
    return m_bottomRatio;
  }

  void layout(const Rect& workspaceBounds);

  // Renders the central widget and all docked panels into the active main window frame.
  // Floating docks backed by native OS windows are rendered via renderFloatingWindows().
  void render(render::Renderer& renderer, const Theme& theme);

  // Renders every detached floating dock widget into its own native OS RenderWindow.
  void renderFloatingWindows(render::Renderer& renderer, const Theme& theme, bool presentFrame = true);
  bool renderFloatingWindow(DockWidget* dock, render::Renderer& renderer, const Theme& theme, bool presentFrame = true);

  // Drains OS events for all floating native dock windows, updating bounds on move/resize
  // and redocking automatically when a user closes a floating window.
  void pollFloatingWindowEvents(const std::function<void(DockWidget*, const render::InputEvent&)>& handler = {});
  void syncFloatingWindows();

  [[nodiscard]] render::RenderWindow* floatingWindowFor(const DockWidget* dock) const noexcept;
  [[nodiscard]] bool hasNativeFloatingWindow(const DockWidget* dock) const noexcept;

  [[nodiscard]] std::size_t floatingWindowCount() const noexcept {
    return m_floatingWindows.size();
  }

  [[nodiscard]] std::vector<DockWidget*> docksInArea(DockArea area) const;

  [[nodiscard]] std::size_t dockCount() const noexcept {
    return m_docks.size();
  }

  void saveLayout(Settings& settings) const;
  void restoreLayout(const Settings& settings);

  Signal<DockWidget*, render::RenderWindow*> dockFloated;
  Signal<DockWidget*, DockArea> dockRedocked;

private:
  void detachNativeWindow(DockWidget* dock, bool syncBoundsFirst);
  void bindWindowManagerSignals();
  void clearWindowManagerBinding() noexcept;

  struct Node {
    std::vector<Node> children;
    std::vector<DockWidget*> tabs;
    DockWidget* active = nullptr;
    bool horizontal = false;
    float ratio = 0.5f;
    Rect bounds{};
    Rect divider{};
    Rect outerDivider{};
    Transition<float> dividerHover;
    Transition<float> outerHover;
    Node* find(DockWidget* dock);
    void erase(DockWidget* dock);
    bool visible(DockWidget* inserting = nullptr) const;
    DockWidget* selected(DockWidget* inserting = nullptr) const;
    Rect arrange(Rect rect, DockWidget* inserting);
    Node* dividerAt(Vec2 point);
  };

  struct Drop {
    DockArea area = DockArea::None;
    DockWidget* target = nullptr;
    DockArea side = DockArea::None;
    float fraction = .5f;
  };

  using Tree = std::map<DockArea, Node>;
  static void insert(Tree& tree, DockWidget* dock, Drop drop);
  void arrangeRestoreStrip();
  void renderRestoreStrip(render::Renderer& renderer, const Theme& theme);
  Rect arrange(Tree& tree, DockWidget* inserting = nullptr);
  void track(DockWidget* dock);
  void forget(DockWidget* dock);
  void place(DockWidget* dock, Drop drop);
  void restoreDock(DockWidget* dock);
  void updateDrop(Vec2 point);
  void renderIndicators(render::Renderer& renderer, const Theme& theme);
  void finishDrop();
  Rect m_animationTarget{};
  FrameClock::time_point m_previewStart{};
  void saveTree(Settings& settings) const;
  void restoreTree(const Settings& settings);
  Tree m_tree;
  std::unordered_map<const DockWidget*, ScopedConnection> m_lifetimes;
  ScopedConnection m_centralLifetime;
  Rect m_center{};
  Vec2 m_windowOrigin{};
  Vec2 m_units{1, 1};
  DockWidget* m_pressed = nullptr;
  std::optional<Vec2> m_hoverPoint;
  float m_initialRatio = 0.f;
  float m_centerRatio = .5f;
  void resizeTo(Vec2 point);
  Node* m_resizing = nullptr;
  DockArea m_edge = DockArea::None;
  Vec2 m_start{};
  Vec2 m_grab{};
  bool m_dragging = false;
  bool m_floatingBorders = true;
  bool m_waitingForTarget = false;
  Rect m_preview{};
  Drop m_drop{};
  std::vector<std::pair<Rect, Drop>> m_indicators;
  WindowManager* m_windowManager = nullptr;
  ScopedConnection m_wmDestroyedConn;
  ScopedConnection m_wmWindowClosedConn;
  Widget* m_centralWidget = nullptr;
  std::vector<DockWidget*> m_docks;
  std::unordered_map<DockWidget*, render::RenderWindow*> m_floatingWindows;
  std::unordered_map<DockWidget*, DockArea> m_lastDockedAreas;
  Rect m_workspace{};
  Rect m_restoreStrip{};
  std::vector<std::pair<DockWidget*, Rect>> m_restoreButtons;
  Rect m_lastWorkspaceBounds{};
  float m_leftRatio = 0.22f;
  float m_rightRatio = 0.24f;
  float m_topRatio = 0.16f;
  float m_bottomRatio = 0.22f;
};

} // namespace glacier::dock
