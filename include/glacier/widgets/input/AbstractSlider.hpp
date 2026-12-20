#pragma once
#include "glacier/widgets/core/Widget.hpp"

namespace glacier {
class AbstractSlider : public Widget {
public:
  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "AbstractSlider";
  }

  [[nodiscard]] float value() const noexcept {
    return m_value;
  }

  [[nodiscard]] float minimum() const noexcept {
    return m_min;
  }

  [[nodiscard]] float maximum() const noexcept {
    return m_max;
  }

  void setValue(float value);

  void setIntegralValues(bool enabled) {
    m_integralValues = enabled;
    setValue(m_value);
  }

  [[nodiscard]] bool integralValues() const noexcept {
    return m_integralValues;
  }

  void setRange(float low, float high);

  void setSingleStep(float step) noexcept {
    if (step > 0) {
      m_step = step;
    }
  }

  [[nodiscard]] float singleStep() const noexcept {
    return m_step;
  }

  [[nodiscard]] float normalizedValue() const noexcept;
  virtual void setValueFromPoint(Vec2 point) = 0;
  Signal<float> valueChanged;

protected:
  AbstractSlider(float low, float high, float value, Widget* parent);
  float m_min;
  float m_max;
  float m_value;
  float m_step = 1;
  bool m_integralValues{};
};
} // namespace glacier
