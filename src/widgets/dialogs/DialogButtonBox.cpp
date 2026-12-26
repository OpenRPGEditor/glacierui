#include "glacier/widgets/dialogs/DialogButtonBox.hpp"
#include "../../platform/Desktop.hpp"
#include "glacier/core/LayoutDirection.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/core/Widget.hpp"

namespace glacier {
DialogButtonMetrics DialogButtonMetrics::system() {
  return platform::Desktop::current().dialogButtons();
}

DialogButtonBox::DialogButtonBox()
: m_metrics(DialogButtonMetrics::system()) {}

void DialogButtonBox::refresh() {
  m_metrics = DialogButtonMetrics::system();
}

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
  layout(bounds, buttons, {});
}

void DialogButtonBox::layout(Rect bounds, Buttons buttons, std::initializer_list<Widget*> leading) const {
  arrange(bounds, buttons, leading, metrics());
}

void DialogButtonBox::previewAlignment(Rect bounds, Buttons buttons, std::optional<DialogAlignment> alignment) const {
  auto style = m_metrics;
  if (alignment) {
    style.alignment = *alignment;
  }

  arrange(bounds, buttons, {}, style);
}

void DialogButtonBox::arrange(Rect bounds, Buttons buttons, std::initializer_list<Widget*> leading, DialogButtonMetrics style) {
  const Widget* anchor = nullptr;
  int count = 0;
  for (auto* button : buttons) {
    if (button && button->isVisible()) {
      if (anchor == nullptr) {
        anchor = button;
      }

      ++count;
      style.width = util::max(style.width, button->sizeHint().width);
    }
  }

  float preferred = 0;
  int extras = 0;
  for (auto* widget : leading) {
    if (widget && widget->isVisible()) {
      if (anchor == nullptr) {
        anchor = widget;
      }

      preferred += widget->sizeHint().width;
      ++extras;
    }
  }

  if (anchor == nullptr) {
    return;
  }

  const auto area = bounds;
  const bool rtl = anchor->isRightToLeft();
  const auto place = [area, rtl](Widget& widget, float left, float width, float height) {
    const Rect logical{.x = left, .y = area.y + ((area.height - height) / 2), .width = width, .height = height};
    widget.setGeometry(visualRect(logical, area, rtl));
  };

  if (extras) {
    const int total = count + extras;
    const float gap = util::clamp(style.spacing, 0.f, util::max(0.f, bounds.width / (total * 2)));
    const float available = util::max(0.f, bounds.width - gap * (total - 1));
    const float desired = preferred + count * style.width;
    const float scale = desired > available ? available / desired : 1.f;
    const bool trailing = count > 0 && style.alignment == DialogAlignment::Left;
    const float groupWidth = (preferred * scale) + (gap * static_cast<float>(extras - 1));
    float cursor = trailing ? bounds.right() - groupWidth : bounds.x;
    for (auto* widget : leading) {
      if (!widget || !widget->isVisible()) {
        continue;
      }

      const auto hint = widget->sizeHint();
      const float height = util::min(bounds.height, util::max(style.height, hint.height));
      const float width = hint.width * scale;
      place(*widget, cursor, width, height);
      cursor += width + gap;
    }

    if (!trailing) {
      bounds.x = cursor;
    }

    bounds.width = util::max(0.F, bounds.width - groupWidth - gap);
    style.spacing = gap;
  }

  if (!count) {
    return;
  }

  const float gap = util::clamp(style.spacing, 0.f, util::max(0.f, bounds.width / (count * 2)));
  const float width = util::max(0.f, util::min(style.width, (bounds.width - gap * (count - 1)) / count));
  const float slack = util::max(0.f, bounds.width - width * count - gap * (count - 1));
  float x = bounds.x;
  if (style.alignment == DialogAlignment::Right || style.alignment == DialogAlignment::Split) {
    x += slack;
  }

  if (style.alignment == DialogAlignment::Center) {
    x += slack / 2;
  }

  const float height = util::max(0.f, util::min(style.height, bounds.height));
  for (auto role : style.order) {
    const auto index = static_cast<size_t>(role);
    if (index >= buttons.size()) {
      continue;
    }

    auto* button = buttons[index];
    if (!button || !button->isVisible()) {
      continue;
    }

    const bool split = role == DialogRole::Apply && style.alignment == DialogAlignment::Split;
    place(*button, split ? bounds.x : x, width, height);
    x += width + gap;
  }
}
} // namespace glacier
