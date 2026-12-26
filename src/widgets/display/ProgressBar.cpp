#include "glacier/widgets/display/ProgressBar.hpp"
#include "glacier/core/Font.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/util/Utilities.hpp"

#include <string>

namespace glacier {

ProgressBar::ProgressBar(float minVal, float maxVal, float value, Widget* parent)
: Widget(parent)
, m_min(minVal)
, m_max(util::max(minVal, maxVal))
, m_value(util::clamp(value, minVal, util::max(minVal, maxVal))) {
  setSizePolicy(SizePolicy::Expanding, SizePolicy::Fixed);
}

void ProgressBar::setValue(float value) {
  const float clamped = util::clamp(value, m_min, m_max);
  if (clamped != m_value) {
    m_value = clamped;
    valueChanged.emit(m_value);
  }
}

void ProgressBar::setRange(float minVal, float maxVal) noexcept {
  m_min = minVal;
  m_max = util::max(minVal, maxVal);
  m_value = util::clamp(m_value, m_min, m_max);
}

float ProgressBar::progress() const noexcept {
  return util::invLerp(m_min, m_max, m_value);
}

Size ProgressBar::sizeHint() const {
  return {180.0f, 22.0f};
}

void ProgressBar::paint(render::Renderer& renderer, const Theme& theme) {
  const Rect& g = geometry();
  renderer.drawRect(g, theme.palette.surface, theme.palette.border, theme.metrics.cornerRadius, theme.metrics.borderWidth);
  const Rect inner = util::rectInset(g, Margins::uniform(1.0f));
  const float pct = m_fill.sample(progress(), renderer.frameTime(), renderer.transitionMs());
  const std::string text = std::to_string(static_cast<int>(util::round(pct * 100.f))) + "%";
  const auto& palette = theme.palette;
  if (inner.width <= 0 || inner.height <= 0) {
    return;
  }

  // Digits and the percent sign sit above the baseline. Reserve the
  // ascent, without shrinking them to make room for unused descenders.
  const auto& fonts = FontManager::current();
  auto font = fonts.defaultFont();
  auto size = renderer.measureText(text);
  auto ascent = fonts.metrics(font).ascent;
  const auto available = util::rectInset(inner, Margins::uniform(renderer.pixelSize()));
  while (size.width > 0 && ascent > 0 && font.pointSize > 1.F && (size.width > available.width || ascent > available.height)) {
    const auto factor = util::min(available.width / size.width, available.height / ascent);
    font.pointSize = util::max(1.F, util::floor(font.pointSize * factor));
    size = renderer.measureText(text, font);
    ascent = fonts.metrics(font).ascent;
  }

  const auto center = util::rectCenter(inner);
  const Vec2 position{.x = center.x - (size.width * 0.5F), .y = center.y - (size.height * 0.5F)};
  const auto label = [&](Color color) {
    if (size.width <= inner.width && ascent <= inner.height) {
      renderer.drawText(position, text, color, font);
    }
  };

  renderer.pushClipRect(inner);
  label(render::Renderer::ensureReadableText(palette.textPrimary, palette.surface));

  // The same clip cuts the fill and its label, including partial glyphs.
  const float width = util::round(inner.width * pct);
  if (width > 0.f) {
    renderer.pushClipRect({inner.x, inner.y, width, inner.height});
    renderer.drawRectFilled({inner.x, inner.y, width, inner.height}, palette.accent, util::max(0.f, theme.metrics.cornerRadius - 1.f));
    label(render::Renderer::ensureReadableText(palette.accentText, palette.accent));
    renderer.popClipRect();
  }

  renderer.popClipRect();
}

} // namespace glacier
