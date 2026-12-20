#pragma once
#include "glacier/widgets/core/Widget.hpp"

namespace glacier {
class AbstractButton : public Widget {
public:
  [[nodiscard]] std::string_view styleType() const noexcept override { return "AbstractButton"; }

  [[nodiscard]] std::string_view text() const noexcept { return m_text; }

  void setText(std::string text);

  [[nodiscard]] bool isChecked() const noexcept { return m_checked; }

  [[nodiscard]] bool isCheckable() const noexcept { return m_checkable; }

  void setCheckable(bool enabled);
  virtual void setChecked(bool checked);
  void click();
  Signal<> clicked;
  Signal<bool> toggled;

protected:
  AbstractButton(std::string text, Widget* parent, bool checkable);

  virtual bool nextChecked() const { return !m_checked; }

  std::string m_text;
  bool m_checked = false;

private:
  bool m_checkable;
};
} // namespace glacier
