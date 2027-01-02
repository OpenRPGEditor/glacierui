#include "glacier/widgets/input/DoubleSpinBox.hpp"
#include "glacier/util/Utilities.hpp"
#include "SpinEditPriv.hpp"
#include "SpinWheel.hpp"
#include "widgets/core/ControlArrows.hpp"

#include <iomanip>
#include <sstream>

namespace glacier {

DoubleSpinBox::DoubleSpinBox(double minVal, double maxVal, double value, Widget* parent)
: Widget(parent)
, m_min(minVal)
, m_max(util::max(minVal, maxVal))
, m_value(util::clamp(value, minVal, util::max(minVal, maxVal))) {
  setSizePolicy(SizePolicy::Expanding, SizePolicy::Fixed);
}

double DoubleSpinBox::previewValue() const noexcept {
  return m_edit && isEnabled() && isVisible() ? detail::spinValue(*this, *m_edit) : m_value;
}

bool DoubleSpinBox::hasPendingChange() const noexcept {
  return previewValue() != m_value;
}

void DoubleSpinBox::setValue(double value) {
  m_edit.reset();
  const double clamped = util::clamp(value, m_min, m_max);
  if (clamped != m_value) {
    m_value = clamped;
    valueChanged.emit(m_value);
  }
}

void DoubleSpinBox::setRange(double minVal, double maxVal) {
  m_min = minVal;
  m_max = util::max(minVal, maxVal);
  setValue(m_value);
}

Rect DoubleSpinBox::minusButtonRect() const noexcept {
  return detail::spinButtonRect(geometry(), skButtonWidth, detail::Arrow::Down);
}

Rect DoubleSpinBox::plusButtonRect() const noexcept {
  return detail::spinButtonRect(geometry(), skButtonWidth, detail::Arrow::Up);
}

bool DoubleSpinBox::handleEvent(const render::InputEvent& event) {
  return detail::spinEdit(*this, m_edit, event);
}

bool DoubleSpinBox::handleWheel(float delta, Vec2 pointer) {
  if (isEnabled() && isVisible() && geometry().contains(pointer)) {
    detail::finishSpinEdit(*this, m_edit);
  }

  return detail::spinWheel(*this, m_wheelRemainder, delta, pointer);
}

bool DoubleSpinBox::handleMouseMove(const Vec2& p) {
  if (!isVisible() || !isEnabled() || !util::rectContainsPoint(geometry(), p)) {
    m_hoveredButton = 0;
    setHovered(false);
    return false;
  }

  setHovered(true);
  if (util::rectContainsPoint(minusButtonRect(), p)) {
    m_hoveredButton = -1;
  } else if (util::rectContainsPoint(plusButtonRect(), p)) {
    m_hoveredButton = 1;
  } else {
    m_hoveredButton = 0;
  }

  return true;
}

bool DoubleSpinBox::handleClick(const Vec2& p) {
  if (!isVisible() || !isEnabled() || !util::rectContainsPoint(geometry(), p)) {
    return false;
  }

  const Rect minusRect = minusButtonRect();
  if (minusRect.width > 0.0f && util::rectContainsPoint(minusRect, p)) {
    stepDown();
  } else if (minusRect.width > 0.0f && util::rectContainsPoint(plusButtonRect(), p)) {
    stepUp();
  } else {
    return false;
  }

  return true;
}

Size DoubleSpinBox::sizeHint() const {
  return {140.0f, 28.0f};
}

void DoubleSpinBox::paint(render::Renderer& renderer, const Theme& theme) {
  const WidgetState st = interactionState();
  const Color fill = isEnabled() ? theme.palette.base : theme.palette.windowBg;
  const Color border = (st == WidgetState::Hover || st == WidgetState::Active) ? theme.palette.accent : theme.palette.border;
  const Color textCol = (st == WidgetState::Disabled) ? theme.palette.textDisabled : theme.palette.textPrimary;

  const Rect& g = geometry();
  const auto style = animatedStyle(renderer, theme, "DoubleSpinBox", {textCol, fill, border, theme.metrics.borderWidth, theme.metrics.cornerRadius});
  renderer.drawRect(g, style.background, style.border, style.radius, style.borderWidth);

  std::ostringstream oss;
  oss << std::fixed << std::setprecision(2) << m_value;
  const std::string valStr = oss.str();

  const Rect minusRect = minusButtonRect();
  const float valueW = g.width - minusRect.width;
  const Rect valueZone = util::rectInset({g.x, g.y, valueW, g.height}, Margins{8.0f, 1.0f, 4.0f, 1.0f});
  if (m_edit && isEnabled() && isFocused()) {
    m_edit->setGeometry(detail::spinTextRect(*this));
    m_edit->render(renderer, theme);
  } else {
    renderer.pushClipRect(valueZone);
    const Size valSize = renderer.measureText(valStr);
    renderer.drawText({valueZone.x, util::centerTextInRect(g, valSize).y}, valStr, style.foreground);
    renderer.popClipRect();
  }

  const Rect plusRect = plusButtonRect();
  detail::drawSpinButtons(renderer, theme, plusRect, minusRect, isEnabled() && isHovered() ? m_hoveredButton : 0, style.foreground);
}

} // namespace glacier
