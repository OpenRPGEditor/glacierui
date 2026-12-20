#include "SpringLayout.hpp"

#include <algorithm>
#include <vector>

namespace glacier::detail {
namespace {
// Preserve distances within a group of controls. Only the space between
// groups is flexible. Work from the authored positions on each resize.
void arrangeLine(std::span<Placement> items, Rect area, Placement& anchor) {
  const bool horizontal = anchor.horizontal;
  const auto primary = [=](Rect r) {
    return horizontal ? r.x : r.y;
  };

  const auto extent = [=](Rect r) {
    return horizontal ? r.width : r.height;
  };

  const auto cross = [=](Rect r) {
    return horizontal ? r.y : r.x;
  };

  const auto thickness = [=](Rect r) {
    return horizontal ? r.height : r.width;
  };

  const float line = cross(anchor.rect) + thickness(anchor.rect) / 2;

  struct Entry {
    Placement* item;
    float center;
    float gap{};
  };

  std::vector<Entry> row;
  for (auto& item : items) {
    if (item.arranged || !item.widget->isVisible() || (item.spring && item.horizontal != horizontal)) {
      continue;
    }

    const auto r = item.rect;
    if (&item != &anchor && (line < cross(r) || line >= cross(r) + thickness(r))) {
      continue;
    }

    row.push_back({&item, primary(r) + extent(r) / 2});
  }

  std::ranges::stable_sort(row, {}, &Entry::center);
  float remaining = extent(area);
  float weight = 0;
  const Placement* previous = nullptr;
  for (auto& [item, center, gap] : row) {
    if (item->spring) {
      item->arranged = true;
      weight += item->spring->weight();
    } else {
      if (previous && !previous->spring) {
        gap = util::max(0.f, primary(item->rect) - primary(previous->rect) - extent(previous->rect));
      }

      remaining -= gap + extent(item->rect);
    }

    previous = item;
  }

  float cursor = primary(area);
  const float unit = util::max(0.f, remaining) / weight;
  for (auto [item, center, gap] : row) {
    cursor += gap;
    auto& r = item->rect;
    const float size = item->spring ? unit * item->spring->weight() : extent(r);
    if (horizontal) {
      r.x = cursor;
      r.width = size;
    } else {
      r.y = cursor;
      r.height = size;
    }

    cursor += size;
  }
}
} // namespace

void arrangeSprings(std::span<Placement> items, Rect area) {
  // Each row or column is handled once, by its first spring.
  for (auto& item : items) {
    if (item.spring && !item.arranged && item.widget->isVisible()) {
      arrangeLine(items, area, item);
    }
  }
}

void arrangeSprings(Widget& owner) {
  const auto& children = owner.children();
  if (std::ranges::none_of(children, [](const auto& child) {
        return dynamic_cast<Spring*>(child.get());
      })) {
    return;
  }

  std::vector<Placement> items;
  items.reserve(children.size());
  for (const auto& child : children) {
    if (auto* widget = dynamic_cast<Widget*>(child.get())) {
      auto* spring = dynamic_cast<Spring*>(widget);
      items.push_back({widget, widget->geometry(), spring, spring && spring->horizontal()});
    }
  }

  arrangeSprings(items, owner.contentsRect());
  for (auto& item : items) {
    if (item.spring) {
      item.spring->Widget::setGeometry(item.rect);
    } else if (item.rect != item.widget->geometry()) {
      item.widget->setGeometry(item.rect);
    }
  }
}
} // namespace glacier::detail
