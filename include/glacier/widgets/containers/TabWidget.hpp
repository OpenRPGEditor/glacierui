#pragma once

#include "glacier/widgets/core/Widget.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace glacier {

class TabWidget : public Widget {
public:
  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "TabWidget";
  }

  static constexpr float skTabBarHeight = 32.0f;

  explicit TabWidget(Widget* parent = nullptr);

  // Pages remain owned by the caller. A title alone creates a tab for an
  // external page stack. Removing a tab hides its page without deleting it.
  int addTab(Widget* page, std::string title);
  int addTab(std::string title);

  // A layout key stays with its tab even when the title or position changes.
  int addNamedTab(std::string key, std::string title);
  [[nodiscard]] std::string_view tabKey(int index) const noexcept;
  [[nodiscard]] int indexOfKey(std::string_view key) const noexcept;

  void removeTab(int index);
  void moveTab(int from, int to);
  void setTabText(int index, std::string title);
  void setCurrentIndex(int index);

  [[nodiscard]] int currentIndex() const noexcept {
    return m_currentIndex;
  }

  [[nodiscard]] int count() const noexcept {
    return static_cast<int>(m_tabs.size());
  }

  [[nodiscard]] Widget* page(int index) const noexcept;
  [[nodiscard]] std::string_view tabText(int index) const noexcept;
  void setMovable(bool movable);

  [[nodiscard]] bool isMovable() const noexcept {
    return m_movable;
  }

  void setScrollButtonsVisible(bool visible);

  [[nodiscard]] bool scrollButtonsVisible() const noexcept {
    return m_scrollButtons;
  }

  [[nodiscard]] Rect scrollButtonRect(bool right) const noexcept;
  void setAddButtonVisible(bool visible);

  [[nodiscard]] bool addButtonVisible() const noexcept {
    return m_addButton;
  }

  [[nodiscard]] Rect addButtonRect() const noexcept;
  void setTabsClosable(bool closable);

  [[nodiscard]] bool tabsClosable() const noexcept {
    return m_closable;
  }

  enum class Side : std::uint8_t {
    Leading,
    Trailing,
  };

  // Empty text removes the button. Per-tab actions follow their tab on reorder.
  void setTabButton(int index, Side side, std::string text);
  void setBarButton(Side side, std::string text);
  [[nodiscard]] std::string_view tabButtonText(int index, Side side) const noexcept;
  [[nodiscard]] std::string_view barButtonText(Side side) const noexcept;
  [[nodiscard]] Rect tabButtonRect(int index, Side side) const noexcept;
  [[nodiscard]] Rect barButtonRect(Side side) const noexcept;

  void setMouseNavigationEnabled(bool enabled) noexcept {
    m_mouseNavigation = enabled;
  }

  [[nodiscard]] bool mouseNavigationEnabled() const noexcept {
    return m_mouseNavigation;
  }

  Signal<int, Side> tabButtonClicked;
  Signal<Side> barButtonClicked;

  // An individual override follows the tab when moved.
  void setTabClosable(int index, bool closable);
  [[nodiscard]] bool isTabClosable(int index) const noexcept;
  [[nodiscard]] Rect tabRect(int index) const noexcept;
  [[nodiscard]] Rect tabCloseRect(int index) const noexcept;
  [[nodiscard]] int tabAt(const Vec2& pos) const noexcept;

  void setGeometry(const Rect& rect) override;
  bool handleEvent(const render::InputEvent& event);
  void render(render::Renderer& renderer, const Theme& theme) override;
  [[nodiscard]] Size sizeHint() const override;

  Signal<int> currentChanged;
  Signal<> tabAddRequested;
  // The host may veto a close by leaving the tab in place.
  Signal<int> tabCloseRequested;
  Signal<int, int> tabMoved;

private:
  struct Button {
    std::string text;
    float width{};
  };

  struct Buttons {
    Button leading;
    Button trailing;

    [[nodiscard]] float width() const noexcept {
      return leading.width + trailing.width;
    }
  };

  struct Tab {
    Widget* page{};
    std::string title;
    std::string key;
    std::optional<bool> closable{};
    float width{};
    float offset{};
    Buttons buttons{};
  };

  int append(Widget* page, std::string title, std::string key = {});
  void setButton(Button& button, std::string text);
  [[nodiscard]] Rect innerBar() const noexcept;
  void updateTabs();
  void revealCurrent();
  [[nodiscard]] Rect strip() const noexcept;

  [[nodiscard]] bool valid(int index) const noexcept {
    return index >= 0 && index < count();
  }

  Transition<Vec2> m_indicator;
  float m_previousWidth = 0.f;
  std::vector<Tab> m_tabs;
  int m_currentIndex = 0;
  bool m_movable{};
  bool m_closable{};
  float m_totalWidth{};
  float m_scroll{};
  bool m_overflow{};
  bool m_scrollButtons{};
  bool m_addButton{};
  bool m_pressedAdd{};
  bool m_mouseNavigation{};
  Buttons m_barButtons;
  std::optional<Side> m_pressedSide;
  int m_pressedTab = -1;
  Vec2 m_pointer{-1, -1};
  float m_pressX{};
  int m_pressedClose = -1;
  int m_drag = -1;
  int m_target = -1;
};
} // namespace glacier
