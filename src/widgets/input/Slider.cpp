#include "glacier/widgets/input/Slider.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/util/Utilities.hpp"
#include "widgets/core/Indicators.hpp"

namespace glacier {

Slider::Slider(float minVal, float maxVal, float value, Widget* parent)
: AbstractSlider(minVal, maxVal, value, parent) {
  setSizePolicy(SizePolicy::Expanding, SizePolicy::Fixed);
}

Rect Slider::trackRect() const noexcept {
  const Rect& bounds = geometry();
  constexpr float trackHeight = 6.0F;
  const float top = util::floor(util::rectCenter(bounds).y - (trackHeight * 0.5F));
  return {.x = bounds.x, .y = top, .width = bounds.width, .height = trackHeight};
}

Rect Slider::knobRect() const noexcept {
  const Rect& g = geometry();
  const Rect track = trackRect();
  const float diameter = util::max(0.f, util::min(skKnobWidth, util::min(g.width, g.height)));
  const float center = util::rectCenter(g).y;
  return visualRect({.x = track.x + ((track.width - diameter) * normalizedValue()), .y = center - (diameter / 2), .width = diameter, .height = diameter});
}

Rect Slider::hitRect() const noexcept {
  return util::rectExpandVec2(geometry(), {skKnobWidth * 0.5f, 4.0f});
}

void Slider::setValueFromPosition(float x) {
  const Rect track = trackRect();
  const float halfKnob = knobRect().width * .5f;
  if (track.width <= 2 * halfKnob) {
    return;
  }

  const float fraction = util::invLerp(track.x + halfKnob, track.right() - halfKnob, visualPoint({.x = x, .y = track.y}).x);
  setValue(util::lerp(m_min, m_max, fraction));
}

Size Slider::sizeHint() const {
  return {util::max(140.0f, minimumSize().width), util::max(26.0f, minimumSize().height)};
}

void Slider::paint(render::Renderer& renderer, const Theme& theme) {
  const auto& p = theme.palette;
  const auto ink = !isEnabled() ? p.textDisabled : isPressed() ? p.accent : isHovered() ? util::colorLerp(p.accent, p.textPrimary, .28f) : util::colorLerp(p.accent, p.textSecondary, .35f);
  const auto style = animatedStyle(renderer, theme, "Slider", {ink, p.base, p.border, 1.f, 3.f});
  const auto track = trackRect();
  const auto knob = knobRect();
  renderer.drawRect(track, style.background, style.border, style.radius, style.borderWidth);
  const auto center = util::rectCenter(knob);
  const Rect fill = isRightToLeft() ? Rect{.x = center.x, .y = track.y, .width = track.right() - center.x, .height = track.height}
                                    : Rect{.x = track.x, .y = track.y, .width = center.x - track.x, .height = track.height};
  renderer.drawRectFilled(fill, style.foreground, style.radius);
  detail::valueMarker(renderer, center, knob.width * .5f, style.foreground, style.background);
  renderer.drawRectBorderGradient(knob, util::colorLerp(style.foreground, p.textPrimary, .5f), style.border, renderer.pixelSize(), knob.width * .5f);
  if (isEnabled() && isPressed()) {
    detail::dot(renderer, center, knob.width * .17f, p.accentText);
  }
}

void Slider::paintFocus(render::Renderer& renderer, const Theme& theme) {
  const auto ring = util::rectExpandVec2(knobRect(), {1, 1});
  renderer.drawRectBorder(ring, theme.palette.accent, 1.5f, ring.width / 2);
}
} // namespace glacier
