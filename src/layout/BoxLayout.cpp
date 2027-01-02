#include "glacier/layout/BoxLayout.hpp"
#include "glacier/core/LayoutDirection.hpp"
#include "glacier/layout/Spring.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/core/Widget.hpp"

#include <algorithm>
#include <vector>

namespace glacier {

namespace {

bool isItemParticipating(const BoxLayout::Item& item) noexcept {
  if (!item.widget) {
    return true;
  }

  return item.widget->isVisible() || item.widget->sizePolicy().retainSizeWhenHidden();
}

// Query each child once for both axes. A container's minimumSizeHint()
// measures its descendants, so asking twice doubles the work at every level.
Size widgetMinimum(const Widget& widget) noexcept {
  const auto policy = widget.sizePolicy();
  const auto minimum = widget.minimumSize();
  const auto hinted = minimum.expandedTo(widget.minimumSizeHint());
  const auto preferred = policy.canShrink(Orientation::Horizontal) && policy.canShrink(Orientation::Vertical) ? hinted : hinted.expandedTo(widget.sizeHint());
  const auto axis = [&](Orientation orientation, float explicitSize, float minSize, float preferredSize) {
    if (policy.ignoresSizeHint(orientation)) {
      return explicitSize;
    }

    return policy.canShrink(orientation) ? minSize : preferredSize;
  };

  return {axis(Orientation::Horizontal, minimum.width, hinted.width, preferred.width), axis(Orientation::Vertical, minimum.height, hinted.height, preferred.height)};
}

float widgetHintPrimary(const Widget& w, Orientation primary) noexcept {
  const SizePolicy policy = w.sizePolicy();
  const Size explicitMin = w.minimumSize();
  const Size explicitMax = w.maximumSize();
  const Size hint = w.sizeHint();
  const float minVal = (primary == Orientation::Horizontal) ? explicitMin.width : explicitMin.height;
  const float maxVal = (primary == Orientation::Horizontal) ? explicitMax.width : explicitMax.height;
  const float hintVal = policy.ignoresSizeHint(primary) ? 0.0f : ((primary == Orientation::Horizontal) ? hint.width : hint.height);
  return util::clamp(hintVal, minVal, util::max(minVal, maxVal));
}

float widgetMaxPrimary(const Widget& w, Orientation primary) noexcept {
  const SizePolicy policy = w.sizePolicy();
  const Size explicitMax = w.maximumSize();
  const Size hint = w.sizeHint();
  const float maxVal = (primary == Orientation::Horizontal) ? explicitMax.width : explicitMax.height;
  const float hintVal = (primary == Orientation::Horizontal) ? hint.width : hint.height;

  if (!policy.canGrow(primary)) {
    return util::min(maxVal, hintVal);
  }

  return maxVal;
}

} // namespace

BoxLayout::BoxLayout(Orientation orientation, Widget* owner)
: Layout(owner)
, m_orientation(orientation) {}

void BoxLayout::addWidget(Widget* widget) {
  addWidget(widget, 0, Alignment::Stretch);
}

void BoxLayout::addWidget(Widget* widget, int stretch, Alignment alignment) {
  if (!widget) {
    return;
  }

  m_items.push_back(Item{widget, util::max(0, stretch), alignment, 0.0f});
  invalidate();
}

void BoxLayout::addStretch(int stretch) {
  m_items.push_back(Item{nullptr, util::max(1, stretch), Alignment::Stretch, 0.0f});
  invalidate();
}

void BoxLayout::addSpacing(float pixels) {
  m_items.push_back(Item{nullptr, 0, Alignment::Stretch, util::max(0.0f, pixels)});
  invalidate();
}

Size BoxLayout::sizeHint() const {
  const bool horizontal = (m_orientation == Orientation::Horizontal);
  float primary = 0.0f;
  float secondary = 0.0f;
  int visibleCount = 0;

  for (const auto& item : m_items) {
    if (!isItemParticipating(item)) {
      continue;
    }

    Size hint{};
    if (item.widget) {
      hint = item.widget->sizeHint();
    } else if (item.spacerSize > 0.0f) {
      hint = horizontal ? Size{item.spacerSize, 0.0f} : Size{0.0f, item.spacerSize};
    }

    if (visibleCount > 0) {
      primary += spacing();
    }

    if (horizontal) {
      primary += hint.width;
      secondary = util::max(secondary, hint.height);
    } else {
      primary += hint.height;
      secondary = util::max(secondary, hint.width);
    }

    ++visibleCount;
  }

  const Margins m = margins();
  return horizontal ? Size{primary + m.horizontal(), secondary + m.vertical()} : Size{secondary + m.horizontal(), primary + m.vertical()};
}

Size BoxLayout::minimumSize() const {
  const bool horizontal = (m_orientation == Orientation::Horizontal);
  float primary = 0.0f;
  float secondary = 0.0f;
  int visibleCount = 0;

  for (const auto& item : m_items) {
    if (!isItemParticipating(item)) {
      continue;
    }

    if (visibleCount > 0) {
      primary += spacing();
    }

    if (item.widget) {
      const auto minimum = widgetMinimum(*item.widget);
      primary += horizontal ? minimum.width : minimum.height;
      secondary = util::max(secondary, horizontal ? minimum.height : minimum.width);
    } else if (item.spacerSize > 0.0f) {
      primary += item.spacerSize;
    }

    ++visibleCount;
  }

  const Margins m = margins();
  return horizontal ? Size{primary + m.horizontal(), secondary + m.vertical()} : Size{secondary + m.horizontal(), primary + m.vertical()};
}

Size BoxLayout::maximumSize() const {
  const bool horizontal = (m_orientation == Orientation::Horizontal);
  const Orientation primaryOrient = m_orientation;
  const Orientation secondaryOrient = horizontal ? Orientation::Vertical : Orientation::Horizontal;
  float primary = 0.0f;
  float secondary = 100000.0f;
  int visibleCount = 0;

  for (const auto& item : m_items) {
    if (!isItemParticipating(item)) {
      continue;
    }

    if (visibleCount > 0) {
      primary += spacing();
    }

    if (item.widget) {
      primary += widgetMaxPrimary(*item.widget, primaryOrient);
      secondary = util::min(secondary, widgetMaxPrimary(*item.widget, secondaryOrient));
    } else if (item.stretch > 0) {
      primary = 100000.0f;
    } else {
      primary += item.spacerSize;
    }

    ++visibleCount;
  }

  if (visibleCount == 0) {
    return {100000.0f, 100000.0f};
  }

  const Margins m = margins();
  return horizontal ? Size{util::min(primary + m.horizontal(), 100000.0f), util::min(secondary + m.vertical(), 100000.0f)}
                    : Size{util::min(secondary + m.horizontal(), 100000.0f), util::min(primary + m.vertical(), 100000.0f)};
}

std::uint8_t BoxLayout::expandingDirections() const noexcept {
  std::uint8_t dirs = 0;
  for (const auto& item : m_items) {
    if (!isItemParticipating(item)) {
      continue;
    }

    if (item.widget) {
      dirs |= item.widget->sizePolicy().expandingDirections();
      if (item.stretch > 0) {
        dirs |= (m_orientation == Orientation::Horizontal) ? SizePolicy::skHorizontalDirection : SizePolicy::skVerticalDirection;
      }
    } else if (item.stretch > 0) {
      dirs |= (m_orientation == Orientation::Horizontal) ? SizePolicy::skHorizontalDirection : SizePolicy::skVerticalDirection;
    }
  }

  return dirs;
}

void BoxLayout::setGeometry(const Rect& bounds) {
  const bool rtl = isRightToLeft();
  const Rect inner = util::rectInset(bounds, margins());
  const bool horizontal = (m_orientation == Orientation::Horizontal);

  struct Entry {
    const Item* item = nullptr;
    float size = 0.0f;
    float minSize = 0.0f;
    float secondaryMinimum = 0.0f;
    float maxSize = 100000.0f;
    int stretch = 0;
    bool wantsExpand = false;
    bool canGrow = false;
    bool canShrink = false;
  };

  std::vector<Entry> entries;
  entries.reserve(m_items.size());

  float baseTotal = 0.0f;
  int expandCount = 0;
  bool hasSpring = false;

  const Orientation primaryOrient = m_orientation;
  for (const auto& item : m_items) {
    if (!isItemParticipating(item)) {
      continue;
    }

    Entry e{};
    e.item = &item;
    if (item.widget) {
      const auto minimum = widgetMinimum(*item.widget);
      e.minSize = horizontal ? minimum.width : minimum.height;
      e.secondaryMinimum = horizontal ? minimum.height : minimum.width;
      e.size = widgetHintPrimary(*item.widget, primaryOrient);
      e.maxSize = util::max(e.minSize, widgetMaxPrimary(*item.widget, primaryOrient));
      const SizePolicy policy = item.widget->sizePolicy();
      e.stretch = (item.stretch > 0) ? item.stretch : policy.stretchFor(primaryOrient);
      e.wantsExpand = (item.stretch > 0) || policy.wantsToExpand(primaryOrient);
      e.canGrow = (item.stretch > 0) || policy.canGrow(primaryOrient);
      e.canShrink = policy.canShrink(primaryOrient);
      if (auto* spring = dynamic_cast<Spring*>(item.widget)) {
        hasSpring = true;
        e.stretch = item.stretch > 0 ? item.stretch : spring->weight();
        e.maxSize = util::max(e.maxSize, horizontal ? inner.width : inner.height);
        e.size = e.minSize = 0;
      } else if (item.stretch > 0) {
        e.size = e.minSize;
      }
    } else if (item.stretch > 0) {
      hasSpring = true;
      e.size = 0.0f;
      e.minSize = 0.0f;
      e.maxSize = 100000.0f;
      e.stretch = item.stretch;
      e.wantsExpand = true;
      e.canGrow = true;
      e.canShrink = true;
    } else {
      e.size = item.spacerSize;
      e.minSize = item.spacerSize;
      e.maxSize = item.spacerSize;
    }

    baseTotal += e.size;
    if (e.wantsExpand) {
      ++expandCount;
    }

    entries.push_back(e);
  }

  const float totalSpacing = (entries.size() > 1) ? spacing() * static_cast<float>(entries.size() - 1) : 0.0f;
  const float availablePrimary = horizontal ? inner.width : inner.height;
  float delta = availablePrimary - baseTotal - totalSpacing;

  if (delta > 0.0f) {
    // With springs, only explicitly weighted controls compete for surplus.
    // Reassign a capped control's unused share to the remaining participants.
    const bool useExpanding = (expandCount > 0);
    const auto eligible = [&](const Entry& e) {
      return e.size < e.maxSize && (hasSpring ? e.stretch > 0 : useExpanding ? e.wantsExpand : e.canGrow);
    };

    bool capped;
    do {
      float weightSum = 0;
      for (const auto& e : entries) {
        if (eligible(e)) {
          weightSum += util::max(1, e.stretch);
        }
      }

      if (!weightSum) {
        break;
      }

      capped = false;
      const float unit = delta / weightSum;
      for (auto& e : entries) {
        if (!eligible(e)) {
          continue;
        }

        const float share = unit * util::max(1, e.stretch);
        const float allocation = util::min(e.maxSize - e.size, share);
        capped |= allocation < share;
        e.size += allocation;
        delta -= allocation;
      }
    } while (capped && delta > 0);
  } else if (delta < 0.0f) {
    float shrinkableTotal = 0.0f;
    for (const auto& e : entries) {
      if (e.canShrink && e.size > e.minSize) {
        shrinkableTotal += (e.size - e.minSize);
      }
    }

    float deficit = -delta;
    if (shrinkableTotal > 0.0f) {
      const float ratio = util::min(1.0f, deficit / shrinkableTotal);
      for (auto& e : entries) {
        if (e.canShrink && e.size > e.minSize) {
          e.size -= (e.size - e.minSize) * ratio;
        }
      }
    }
  }

  float cursor = horizontal ? inner.x : inner.y;
  const Orientation secondaryOrient = horizontal ? Orientation::Vertical : Orientation::Horizontal;
  const float availableSecondary = horizontal ? inner.height : inner.width;
  for (std::size_t i = 0; i < entries.size(); ++i) {
    if (i > 0) {
      cursor += spacing();
    }

    const Entry& e = entries[i];
    if (e.item->widget && e.item->widget->isVisible()) {
      Widget* w = e.item->widget;
      const SizePolicy policy = w->sizePolicy();
      const float minSec = e.secondaryMinimum;
      const float hintSec = widgetHintPrimary(*w, secondaryOrient);
      const float maxSec = util::max(minSec, widgetMaxPrimary(*w, secondaryOrient));

      float secondarySize = hintSec;
      if (e.item->alignment == Alignment::Stretch && policy.canGrow(secondaryOrient)) {
        secondarySize = util::clamp(availableSecondary, minSec, maxSec);
      } else {
        secondarySize = util::clamp(hintSec, minSec, util::min(maxSec, availableSecondary));
      }

      float secondaryOffset = 0.0f;
      if (secondarySize < availableSecondary) {
        if (e.item->alignment == Alignment::Center) {
          secondaryOffset = (availableSecondary - secondarySize) * 0.5f;
        } else if (e.item->alignment == Alignment::Trailing) {
          secondaryOffset = availableSecondary - secondarySize;
        }
      }

      Rect childRect{};
      if (horizontal) {
        childRect = {cursor, inner.y + secondaryOffset, e.size, secondarySize};
      } else {
        childRect = {inner.x + secondaryOffset, cursor, secondarySize, e.size};
      }

      w->setGeometry(visualRect(childRect, bounds, rtl));
    }

    cursor += e.size;
  }

  markClean();
}

} // namespace glacier
