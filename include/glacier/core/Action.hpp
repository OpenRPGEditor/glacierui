#pragma once

#include "glacier/core/Image.hpp"
#include "glacier/core/Keyboard.hpp"
#include "glacier/core/Object.hpp"
#include "glacier/core/Signal.hpp"

#include <string>
#include <string_view>

namespace glacier {

// QAction-style command shared across MenuBar, ToolBar, and shortcuts.
class Action : public Object {
public:
  explicit Action(std::string text, Object* parent = nullptr)
  : Object(parent, text)
  , m_text(std::move(text)) {}

  ~Action() override {
    leaveGroup();
  }

  void setDecoration(std::string text) {
    m_decoration = std::move(text);
    m_decorationIcon = {};
  }

  void setDecoration(Image image) {
    m_decorationIcon = std::move(image);
    m_decoration.clear();
  }

  [[nodiscard]] std::string_view decorationText() const noexcept {
    return m_decoration;
  }

  [[nodiscard]] const Image& decorationIcon() const noexcept {
    return m_decorationIcon;
  }

  [[nodiscard]] bool isRadio() const noexcept {
    return bool(m_group);
  }

  [[nodiscard]] std::string_view text() const noexcept {
    return m_text;
  }

  [[nodiscard]] const Image& icon() const noexcept {
    return m_icon;
  }

  void setIcon(Image image) {
    m_icon = std::move(image);
  }

  [[nodiscard]] std::string_view toolTip() const noexcept {
    return m_toolTip;
  }

  void setToolTip(std::string text) {
    m_toolTip = std::move(text);
  }

  void setText(std::string text) {
    m_text = std::move(text);
  }

  [[nodiscard]] std::string_view shortcut() const noexcept {
    return m_shortcut;
  }

  void setShortcut(std::string shortcut) {
    m_shortcut = std::move(shortcut);
  }

  void setShortcut(Key key, KeyModifier modifiers = KeyModifier::NoModifier) {
    setShortcut(shortcutName(key, modifiers));
  }

  [[nodiscard]] bool isEnabled() const noexcept {
    return m_enabled;
  }

  void setEnabled(bool enabled) noexcept {
    m_enabled = enabled;
  }

  [[nodiscard]] bool isCheckable() const noexcept {
    return m_checkable;
  }

  void setCheckable(bool checkable) {
    if (!checkable) {
      leaveGroup();
      setChecked(false);
    }

    m_checkable = checkable;
  }

  [[nodiscard]] bool isChecked() const noexcept {
    return m_checked;
  }

  void setChecked(bool checked) {
    if (m_checkable && m_checked != checked) {
      m_checked = checked;
      if (m_group) {
        auto* previous = m_group->checked;
        m_group->checked = checked ? this : nullptr;
        if (checked && previous && previous != this) {
          previous->m_checked = false;
          previous->toggled.emit(false);
        }
      }

      if (m_checked == checked) {
        toggled.emit(checked);
      }
    }
  }

  void trigger() {
    if (!m_enabled) {
      return;
    }

    if (m_checkable) {
      setChecked(isRadio() || !m_checked);
    }

    triggered.emit(m_checked);
  }

  Signal<bool> triggered;
  Signal<bool> toggled;

private:
  friend class ActionGroup;

  struct Selection {
    Action* checked = nullptr;
  };

  void leaveGroup() {
    if (m_group && m_group->checked == this) {
      m_group->checked = nullptr;
    }

    m_group.reset();
  }

  std::shared_ptr<Selection> m_group;
  std::string m_decoration;
  Image m_decorationIcon;
  Image m_icon;
  std::string m_toolTip;
  std::string m_text;
  std::string m_shortcut;
  bool m_enabled = true;
  bool m_checkable = false;
  bool m_checked = false;
};

// Actions in a group share one selection across menus and toolbars.
class ActionGroup {
public:
  void addAction(Action* action) {
    if (!action || action->m_group == m_selection) {
      return;
    }

    action->leaveGroup();
    action->m_group = m_selection;
    action->setCheckable(true);
    if (action->isChecked()) {
      if (m_selection->checked) {
        m_selection->checked->setChecked(false);
      }

      m_selection->checked = action;
    }
  }

  [[nodiscard]] Action* checkedAction() const noexcept {
    return m_selection->checked;
  }

private:
  std::shared_ptr<Action::Selection> m_selection = std::make_shared<Action::Selection>();
};
} // namespace glacier
