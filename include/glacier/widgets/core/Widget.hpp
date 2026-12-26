#pragma once

#include "glacier/core/LayoutDirection.hpp"

#include "glacier/core/Object.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/layout/Layout.hpp"
#include "glacier/layout/SizePolicy.hpp"
#include "glacier/render/Renderer.hpp"

#include <memory>
#include <optional>
#include <string>

namespace glacier {

enum class WidgetState : std::uint8_t {
  Idle,
  Hover,
  Active,
  Disabled,
};

class Widget : public Object {
public:
  explicit Widget(Widget* parent = nullptr, std::string name = {});
  ~Widget() override = default;

  [[nodiscard]] Widget* parentWidget() const noexcept;

  // Auto inherits the nearest explicit direction or the application locale.
  void setLayoutDirection(LayoutDirection direction);
  [[nodiscard]] LayoutDirection layoutDirection() const noexcept;

  [[nodiscard]] bool isRightToLeft() const noexcept {
    return layoutDirection() == LayoutDirection::RightToLeft;
  }

  [[nodiscard]] Rect visualRect(Rect logical) const noexcept {
    return glacier::visualRect(logical, geometry(), isRightToLeft());
  }

  [[nodiscard]] Vec2 visualPoint(Vec2 point) const noexcept {
    return glacier::visualPoint(point, geometry(), isRightToLeft());
  }

  [[nodiscard]] virtual bool isVisible() const noexcept {
    return m_visible && !m_developerHidden;
  }

  [[nodiscard]] std::string_view toolTip() const noexcept {
    return m_toolTip;
  }

  void setToolTip(std::string text) {
    m_toolTip = std::move(text);
  }

  void setVisible(bool visible) noexcept;

  [[nodiscard]] bool isEnabled() const noexcept;

  [[nodiscard]] bool isLocallyEnabled() const noexcept {
    return m_enabled;
  }

  void setEnabled(bool enabled) noexcept {
    if (m_enabled != enabled) {
      m_enabled = enabled;
      enabledChanged.emit(enabled);
    }
  }

  [[nodiscard]] bool isHovered() const noexcept {
    return m_hovered;
  }

  void setHovered(bool hovered) noexcept {
    m_hovered = hovered;
  }

  [[nodiscard]] bool isPressed() const noexcept {
    return m_pressed;
  }

  void setPressed(bool pressed) noexcept {
    m_pressed = pressed;
  }

  [[nodiscard]] WidgetState interactionState() const noexcept {
    if (!isEnabled()) {
      return WidgetState::Disabled;
    }

    if (m_pressed) {
      return WidgetState::Active;
    }

    if (m_hovered) {
      return WidgetState::Hover;
    }

    return WidgetState::Idle;
  }

  // Round controls expose their painted radius to the connection designer.
  // Other controls use their rectangular bounds.
  [[nodiscard]] virtual std::optional<float> connectionRadius() const noexcept {
    return {};
  }

  [[nodiscard]] const Rect& geometry() const noexcept {
    return m_geometry;
  }

  [[nodiscard]] virtual Rect contentsRect() const noexcept {
    return m_geometry;
  }

  virtual void setGeometry(const Rect& rect);

  [[nodiscard]] Size minimumSize() const noexcept {
    return m_minimumSize;
  }

  void setMinimumSize(Size size) noexcept {
    m_minimumSize = size;
    updateGeometry();
  }

  [[nodiscard]] Size maximumSize() const noexcept {
    return m_maximumSize;
  }

  void setMaximumSize(Size size) noexcept {
    m_maximumSize = size;
    updateGeometry();
  }

  void setFixedSize(Size size) noexcept {
    m_minimumSize = size;
    m_maximumSize = size;
    updateGeometry();
  }

  void setFixedWidth(float width) noexcept {
    m_minimumSize.width = width;
    m_maximumSize.width = width;
    updateGeometry();
  }

  void setFixedHeight(float height) noexcept {
    m_minimumSize.height = height;
    m_maximumSize.height = height;
    updateGeometry();
  }

  [[nodiscard]] SizePolicy sizePolicy() const noexcept {
    return m_sizePolicy;
  }

  void setSizePolicy(SizePolicy policy) noexcept {
    if (m_sizePolicy != policy) {
      m_sizePolicy = policy;
      updateGeometry();
    }
  }

  void setSizePolicy(SizePolicy::Policy horizontal, SizePolicy::Policy vertical) noexcept {
    SizePolicy updated = m_sizePolicy;
    updated.setHorizontalPolicy(horizontal);
    updated.setVerticalPolicy(vertical);
    setSizePolicy(updated);
  }

  template <std::derived_from<Layout> T, typename... Args>
  T* setLayout(Args&&... args) {
    auto layout = std::make_unique<T>(this, std::forward<Args>(args)...);
    T* raw = layout.get();
    m_layout = std::move(layout);
    m_layout->setGeometry(contentsRect());
    updateGeometry();
    return raw;
  }

  [[nodiscard]] Layout* layout() const noexcept {
    return m_layout.get();
  }

  [[nodiscard]] virtual Size sizeHint() const;
  [[nodiscard]] virtual Size minimumSizeHint() const;

  [[nodiscard]] StyleState styleState() const noexcept {
    return {isEnabled() && isHovered(), isEnabled() && isPressed(), !isEnabled(), m_focused, false};
  }

  // Unnumbered stops follow numbered ones in document order.
  void setTabIndex(int index) noexcept {
    m_tabIndex = index;
  }

  [[nodiscard]] int tabIndex() const noexcept {
    return m_tabIndex;
  }

  void setTabStop(bool enabled) noexcept {
    m_tabStop = enabled;
  }

  [[nodiscard]] std::optional<bool> tabStop() const noexcept {
    return m_tabStop;
  }

  bool isFocused() const noexcept {
    return m_focused;
  }

  void setFocused(bool focus) noexcept {
    m_focused = focus;
  }

  [[nodiscard]] virtual std::string_view styleType() const noexcept {
    return "Widget";
  }

  void registerStyleProperty(std::string name, StyleSheet::Parser parser) {
    m_styleSheet.registerProperty(std::move(name), std::move(parser));
  }

  bool setStyleSheet(std::string_view source) {
    return m_styleSheet.parse(source);
  }

  [[nodiscard]] ControlStyle styled(const Theme& theme, std::string_view type, ControlStyle defaults, bool focused = false, bool checked = false) const;
  void updateGeometry();
  void adjustSize();
  void updateLayout();
  virtual void render(render::Renderer& renderer, const Theme& theme);

  Signal<bool> visibilityChanged;
  Signal<bool> enabledChanged;

protected:
  // A detached page can follow its host without changing ownership.
  static void setHostDirection(Widget& page, LayoutDirection direction);

  [[nodiscard]] virtual bool allowsChildInput(const Widget&) const noexcept {
    return true;
  }

  ControlStyle animatedStyle(render::Renderer& renderer, const Theme& theme, std::string_view type, ControlStyle defaults, bool focused = false, bool checked = false);
  virtual void paint(render::Renderer& renderer, const Theme& theme);
  virtual void paintFocus(render::Renderer& renderer, const Theme& theme);

private:
  friend class JsonLayout;
  void setDeveloperHidden(bool hidden);

  bool m_developerHidden{};
  StyleSheet m_styleSheet;
  Transition<ControlStyle> m_transition;
  int m_tabIndex = -1;
  std::optional<bool> m_tabStop;
  bool m_focused = false;
  bool m_visible = true;
  bool m_enabled = true;
  bool m_hovered = false;
  bool m_pressed = false;
  std::string m_toolTip;
  Rect m_geometry{};
  Size m_minimumSize{0.0f, 0.0f};
  Size m_maximumSize{100000.0f, 100000.0f};
  SizePolicy m_sizePolicy{};
  LayoutDirection m_direction{LayoutDirection::Auto};
  LayoutDirection m_hostDirection{LayoutDirection::Auto};
  std::unique_ptr<Layout> m_layout;
};

} // namespace glacier
