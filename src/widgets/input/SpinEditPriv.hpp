#ifndef GLACIER_WIDGETS_INPUT_SPIN_EDIT_PRIV_HPP
#define GLACIER_WIDGETS_INPUT_SPIN_EDIT_PRIV_HPP

#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"

#include "glacier/widgets/input/LineEdit.hpp"

#include <charconv>
#include <format>
#include <memory>
#include <system_error>
#include <utility>

namespace glacier::detail {

template <class Spin>
Rect spinTextRect(const Spin& spin) {
  auto rect = spin.geometry();
  const float width = spin.minusButtonRect().width;
  rect.width -= width;
  return rect;
}

template <class Spin>
auto spinValue(const Spin& spin, const LineEdit& field) noexcept {
  const auto text = field.text();
  decltype(spin.value()) value{};
  const auto* const end = text.data() + text.size();
  const auto result = std::from_chars(text.data(), end, value);
  if (result.ec == std::errc{} && result.ptr == end && value >= spin.minimum() && value <= spin.maximum()) {
    return value;
  }

  return spin.value();
}

template <class Spin>
void finishSpinEdit(Spin& spin, std::unique_ptr<LineEdit>& edit) {
  if (auto field = std::move(edit)) {
    const auto value = spinValue(spin, *field);
    if (value != spin.value()) {
      spin.setValue(value);
    }
  }
}

template <class Spin>
bool spinEdit(Spin& spin, std::unique_ptr<LineEdit>& edit, const render::InputEvent& event) {
  using enum render::InputEventType;
  const auto key = event.type;
  if (!spin.isEnabled() || !spin.isVisible()) {
    edit.reset();
    return false;
  }

  const auto area = spinTextRect(spin);
  if (key == MouseDown) {
    if (event.button != 1 || !area.contains({event.x, event.y})) {
      finishSpinEdit(spin, edit);
      return false;
    }

    spin.setFocused(true);
  } else if (key == FocusLost || key == KeyTab || key == KeyUp || key == KeyDown) {
    finishSpinEdit(spin, edit);
    return false;
  } else if (!spin.isFocused()) {
    return false;
  }

  if (key == KeyEscape || key == KeyEnter) {
    if (!edit) {
      return false;
    }

    if (key == KeyEnter) {
      finishSpinEdit(spin, edit);
    } else {
      edit.reset();
    }

    return true;
  }

  if (!edit) {
    if (key != MouseDown && key != KeySelectAll && key != TextInput && key != KeyPaste && key != KeyBackspace && key != KeyDelete) {
      return false;
    }

    edit = std::make_unique<LineEdit>(std::format("{}", spin.value()));
    edit->setFocused(true);
    edit->selectAll();
  }

  edit->setGeometry(area);
  return edit->handleEvent(event);
}

} // namespace glacier::detail

#endif
