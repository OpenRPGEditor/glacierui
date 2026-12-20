#include "glacier/widgets/input/AbstractSlider.hpp"
#include <cmath>

namespace glacier {
AbstractSlider::AbstractSlider(float low, float high, float value, Widget* parent)
: Widget(parent)
, m_min(low)
, m_max(util::max(low, high))
, m_value(util::clamp(value, low, m_max)) {}

void AbstractSlider::setValue(float value) {
  if (m_integralValues) {
    value = std::round(value);
  }

  const float result = util::clamp(value, m_min, m_max);
  if (result != m_value) {
    m_value = result;
    valueChanged.emit(result);
  }
}

void AbstractSlider::setRange(float low, float high) {
  const bool visible = isVisible();
  m_min = low;
  m_max = util::max(low, high);
  if (visible != isVisible()) {
    updateGeometry();
  }

  setValue(m_value);
}

float AbstractSlider::normalizedValue() const noexcept {
  return util::invLerp(m_min, m_max, m_value);
}
} // namespace glacier
