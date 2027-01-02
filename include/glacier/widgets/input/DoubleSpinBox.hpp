#pragma once

#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include <memory>

namespace glacier {

class DoubleSpinBox : public Widget {
public:
  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "DoubleSpinBox";
  }

  explicit DoubleSpinBox(double minVal = 0.0, double maxVal = 100.0, double value = 0.0, Widget* parent = nullptr);

  [[nodiscard]] double value() const noexcept {
    return m_value;
  }

  // For routing text actions such as Undo. The editor belongs to the spin box
  // and expires when editing ends or the value is reset.
  [[nodiscard]] LineEdit* activeEditor() noexcept {
    return isFocused() && isEnabled() && isVisible() ? m_edit.get() : nullptr;
  }

  // The value Enter would commit. Invalid or incomplete input keeps the current value.
  [[nodiscard]] double previewValue() const noexcept;

  // True when committing the current text would change value().
  [[nodiscard]] bool hasPendingChange() const noexcept;

  void setValue(double value);
  void setRange(double minVal, double maxVal);

  void setSingleStep(double step) noexcept {
    if (step >= 0) {
      m_step = step;
    }
  }

  [[nodiscard]] double singleStep() const noexcept {
    return m_step;
  }

  [[nodiscard]] double minimum() const noexcept {
    return m_min;
  }

  [[nodiscard]] double maximum() const noexcept {
    return m_max;
  }

  void setWrapping(bool enabled) noexcept {
    m_wrapping = enabled;
  }

  [[nodiscard]] bool wrapping() const noexcept {
    return m_wrapping;
  }

  void stepUp() {
    setValue(m_wrapping && m_step > 0 && m_value == m_max ? m_min : static_cast<double>(util::min<double>(m_max, static_cast<double>(m_value) + m_step)));
  }

  void stepDown() {
    setValue(m_wrapping && m_step > 0 && m_value == m_min ? m_max : static_cast<double>(util::max<double>(m_min, static_cast<double>(m_value) - m_step)));
  }

  static constexpr float skButtonWidth = 24.0f;

  [[nodiscard]] Rect minusButtonRect() const noexcept;
  [[nodiscard]] Rect plusButtonRect() const noexcept;
  bool handleMouseMove(const Vec2& p);
  bool handleWheel(float delta, Vec2 pointer);
  bool handleEvent(const render::InputEvent& event);
  bool handleClick(const Vec2& p);

  [[nodiscard]] Size sizeHint() const override;
  Signal<double> valueChanged;

protected:
  void paint(render::Renderer& renderer, const Theme& theme) override;

private:
  std::unique_ptr<LineEdit> m_edit;
  float m_wheelRemainder = 0;
  bool m_wrapping = false;
  double m_min = 0.0;
  double m_max = 100.0;
  double m_step = 0.1;
  double m_value = 0.0;
  int m_hoveredButton = 0; // -1 = minus, 0 = none, 1 = plus
};

} // namespace glacier
