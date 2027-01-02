#pragma once

#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include <cmath>
#include <concepts>
#include <memory>

namespace glacier {

class SpinBox : public Widget {
public:
  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "SpinBox";
  }

  explicit SpinBox(int minVal = 0, int maxVal = 100, int value = 0, Widget* parent = nullptr);

  [[nodiscard]] int value() const noexcept {
    return m_value;
  }

  static constexpr float skButtonWidth = 24.0f;

  [[nodiscard]] Rect minusButtonRect() const noexcept;
  [[nodiscard]] Rect plusButtonRect() const noexcept;
  bool handleEvent(const render::InputEvent& event);
  bool handleClick(const Vec2& p);
  bool handleMouseMove(const Vec2& p);
  bool handleWheel(float delta, Vec2 pointer);

  // For routing text actions such as Undo. The editor belongs to the spin box
  // and expires when editing ends or the value is reset.
  [[nodiscard]] LineEdit* activeEditor() noexcept {
    return isFocused() && isEnabled() && isVisible() ? m_edit.get() : nullptr;
  }

  // The value Enter would commit. Invalid or incomplete input keeps the current value.
  [[nodiscard]] int previewValue() const noexcept;

  // True when committing the current text would change value().
  [[nodiscard]] bool hasPendingChange() const noexcept;

  void setValue(int value);

  template <std::floating_point T>
  void setValue(T value) {
    if (std::isfinite(value)) {
      setValue(static_cast<int>(util::clamp<double>(std::round(value), m_min, m_max)));
    }
  }

  void setRange(int minVal, int maxVal);

  void setSingleStep(int step) noexcept {
    if (step >= 0) {
      m_step = step;
    }
  }

  [[nodiscard]] int singleStep() const noexcept {
    return m_step;
  }

  [[nodiscard]] int minimum() const noexcept {
    return m_min;
  }

  [[nodiscard]] int maximum() const noexcept {
    return m_max;
  }

  void setWrapping(bool enabled) noexcept {
    m_wrapping = enabled;
  }

  [[nodiscard]] bool wrapping() const noexcept {
    return m_wrapping;
  }

  void stepUp() {
    setValue(m_wrapping && m_step > 0 && m_value == m_max ? m_min : static_cast<int>(util::min<std::int64_t>(m_max, static_cast<std::int64_t>(m_value) + m_step)));
  }

  void stepDown() {
    setValue(m_wrapping && m_step > 0 && m_value == m_min ? m_max : static_cast<int>(util::max<std::int64_t>(m_min, static_cast<std::int64_t>(m_value) - m_step)));
  }

  [[nodiscard]] Size sizeHint() const override;
  Signal<int> valueChanged;

protected:
  void paint(render::Renderer& renderer, const Theme& theme) override;

private:
  std::unique_ptr<LineEdit> m_edit;
  float m_wheelRemainder = 0;
  bool m_wrapping = false;
  int m_min = 0;
  int m_max = 100;
  int m_step = 1;
  int m_value = 0;
  int m_hoveredButton = 0; // -1 = minus, 0 = none, 1 = plus
};

} // namespace glacier
