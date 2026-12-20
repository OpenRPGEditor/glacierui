#pragma once

#include "glacier/core/Action.hpp"
#include "glacier/widgets/core/Widget.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace glacier {

struct ParsedAccelerator {
  std::string displayText;
  char key = '\0';         // Lowercase accelerator char (e.g. 'f' for "&File"), or '\0'.
  int underlineIndex = -1; // Index in displayText to underline, or -1.
};

[[nodiscard]] ParsedAccelerator parseAccelerator(std::string_view raw);

class Menu : public Object {
public:
  explicit Menu(std::string title, Object* parent = nullptr);

  void setTitle(std::string title) {
    m_title = std::move(title);
    m_accel = parseAccelerator(m_title);
  }

  [[nodiscard]] std::string_view title() const noexcept {
    return m_title;
  }

  [[nodiscard]] std::string_view displayTitle() const noexcept {
    return m_accel.displayText;
  }

  [[nodiscard]] char acceleratorKey() const noexcept {
    return m_accel.key;
  }

  [[nodiscard]] int underlineIndex() const noexcept {
    return m_accel.underlineIndex;
  }

  void addAction(Action* action) {
    if (action) {
      m_actions.push_back(action);
    }
  }

  [[nodiscard]] const std::vector<Action*>& actions() const noexcept {
    return m_actions;
  }

private:
  std::string m_title;
  ParsedAccelerator m_accel;
  std::vector<Action*> m_actions;
};

class MenuBar : public Widget {
public:
  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "MenuBar";
  }

  explicit MenuBar(Widget* parent = nullptr)
  : Widget(parent, "MenuBar") {}

  Menu* addMenu(std::string title) {
    return emplaceChild<Menu>(std::move(title), this);
  }

  [[nodiscard]] std::vector<Menu*> menus() const;

  [[nodiscard]] int openMenuIndex() const noexcept {
    return m_openMenuIndex;
  }

  void setOpenMenuIndex(int index) noexcept {
    m_openMenuIndex = index;
    m_hoveredActionIndex = -1;
    m_pointerDown = false;
  }

  void closeMenus() noexcept {
    setOpenMenuIndex(-1);
  }

  [[nodiscard]] Rect menuHeaderRect(int index) const noexcept;
  [[nodiscard]] Rect dropdownRect(int menuIndex) const noexcept;
  [[nodiscard]] Rect actionRect(int menuIndex, int actionIndex) const noexcept;

  // Route the full pointer sequence here so a press on a header can drag into a menu.
  bool handleEvent(const render::InputEvent& event);
  // Convenience for callers that already recognize a complete click.
  bool handleClick(const Vec2& pos);
  bool handleMouseMove(const Vec2& pos);
  bool handleKey(const render::InputEvent& event);
  bool handleAccelerator(char key);

  void clearHover() noexcept {
    m_hoveredMenuIndex = -1;
    m_hoveredActionIndex = -1;
  }

  void render(render::Renderer& renderer, const Theme& theme) override;
  void renderOpenPopup(render::Renderer& renderer, const Theme& theme);

  [[nodiscard]] Size sizeHint() const override {
    return {400.0f, 26.0f};
  }

protected:
  void paint(render::Renderer& renderer, const Theme& theme) override;

private:
  bool canInteract();
  int m_openMenuIndex = -1;
  int m_hoveredMenuIndex = -1;
  int m_hoveredActionIndex = -1;
  bool m_pointerDown = false;
};

} // namespace glacier
