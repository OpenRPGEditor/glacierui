#include "glacier/widgets/dialogs/DialogButtonBox.hpp"
#include "../../platform/Desktop.hpp"

namespace glacier {
DialogButtonMetrics DialogButtonMetrics::system() { return platform::Desktop::current().dialogButtons(); }

DialogButtonBox::DialogButtonBox()
: m_metrics(DialogButtonMetrics::system()) {}

void DialogButtonBox::refresh() { m_metrics = DialogButtonMetrics::system(); }

DialogButtonMetrics DialogButtonBox::metrics() const {
  auto result = m_metrics;
  if (m_alignment) {
    result.alignment = *m_alignment;
  }
  if (s_userAlignment) {
    result.alignment = *s_userAlignment;
  }
  return result;
}

void DialogButtonBox::layout(Rect bounds, Buttons buttons) const {
  auto style = metrics();
  int count = 0;
  for (auto* button : buttons) {
    if (button && button->isVisible()) {
      ++count;
      style.width = util::max(style.width, button->sizeHint().width);
    }
  }
  if (!count) {
    return;
  }
  const float gap = util::clamp(style.spacing, 0.f, util::max(0.f, bounds.width / (count * 2)));
  const float width = util::max(0.f, util::min(style.width, (bounds.width - gap * (count - 1)) / count));
  const float height = util::max(0.f, util::min(style.height, bounds.height));
  const float slack = util::max(0.f, bounds.width - width * count - gap * (count - 1));
  float x = bounds.x;
  if (style.alignment == DialogAlignment::Right || style.alignment == DialogAlignment::Split) {
    x += slack;
  }
  if (style.alignment == DialogAlignment::Center) {
    x += slack / 2;
  }
  for (auto role : style.order) {
    const auto index = static_cast<size_t>(role);
    if (index >= buttons.size()) {
      continue;
    }
    auto* button = buttons[index];
    if (!button || !button->isVisible()) {
      continue;
    }
    button->setGeometry({x, bounds.y + (bounds.height - height) / 2, width, height});
    if (role == DialogRole::Apply && style.alignment == DialogAlignment::Split) {
      button->setGeometry({bounds.x, bounds.y + (bounds.height - height) / 2, width, height});
    }
    x += width + gap;
  }
}
} // namespace glacier
