#include "glacier/widgets/bars/ToolBarManager.hpp"
#include "glacier/util/Utilities.hpp"

#include <algorithm>
#include <array>

namespace glacier {
namespace {
using Area = ToolBar::Area;
constexpr std::array gkEdges{Area::Top, Area::Bottom, Area::Left, Area::Right};
constexpr float gkSpacing = 4.F;

bool side(Area area) {
  return area == Area::Left || area == Area::Right;
}
} // namespace

ToolBar& ToolBarManager::addToolBar(std::string name, Area area) {
  auto& bar = *m_owned.emplace_back(std::make_unique<ToolBar>());
  bar.setObjectName(std::move(name));
  bar.setDockArea(area);
  bar.m_manager = this;
  m_order.push_back(&bar);
  return bar;
}

bool ToolBarManager::removeToolBar(ToolBar& bar) {
  if (!std::erase(m_order, &bar)) {
    return false;
  }

  std::erase_if(m_owned, [&](const auto& item) {
    return item.get() == &bar;
  });

  return true;
}

// Work in distances along and across an edge so rows and columns wrap identically.
Rect ToolBarManager::arrange(const std::vector<ToolBar*>& order, std::vector<Slot>& slots, ToolBar* moving, Area target) const {
  Rect free = m_workspace;
  for (const auto edge : gkEdges) {
    const bool vertical = side(edge);
    const float length = vertical ? free.height : free.width;
    float cursor = 0;
    float offset = 0;
    float thickness = 0;
    for (auto* bar : order) {
      if (!bar->isVisible() || (bar == moving ? target != edge : bar->isFloating() || bar->dockArea() != edge)) {
        continue;
      }

      float extent = bar->sizeHint().width;
      if (vertical) {
        extent = bar->m_movable ? 20.f : 10.f;
        for (auto* item : bar->items()) {
          extent += item ? bar->buttonSize() + 6.f : 12.f;
        }
      }

      extent = util::min(extent, length);
      if (cursor > 0 && cursor + extent > length) {
        offset += thickness + gkSpacing;
        cursor = thickness = 0;
      }

      const Rect strip = bar->strip(edge);
      const float depth = util::min(vertical ? strip.width : strip.height, util::max(0.f, (vertical ? free.width : free.height) - offset));
      Rect bounds;
      if (vertical) {
        bounds = {edge == Area::Left ? free.x + offset : free.right() - offset - depth, free.y + cursor, depth, extent};
      } else {
        bounds = {free.x + cursor, edge == Area::Top ? free.y + offset : free.bottom() - offset - depth, extent, depth};
      }

      slots.push_back({bar, bounds});
      thickness = util::max(thickness, depth);
      cursor += extent + gkSpacing;
    }

    const float used = util::min(offset + thickness, vertical ? free.width : free.height);
    if (vertical) {
      free.width -= used;
      if (edge == Area::Left) {
        free.x += used;
      }
    } else {
      free.height -= used;
      if (edge == Area::Top) {
        free.y += used;
      }
    }
  }

  return free;
}

Rect ToolBarManager::layoutIn(Rect workspace) {
  m_workspace = workspace;
  for (auto* bar : m_order) {
    bar->m_workspace = workspace;
  }

  std::vector<Slot> slots;
  const Rect free = arrange(m_order, slots);
  for (auto [bar, bounds] : slots) {
    bar->setGeometry(bounds);
  }

  return free;
}

bool ToolBarManager::preview(ToolBar& bar, Vec2 point) {
  if (!m_workspace.contains(point)) {
    return false;
  }

  auto order = m_order;
  std::erase(order, &bar);
  // Treat the unused end of every occupied row as a drop target too.
  for (const auto edge : gkEdges) {
    if (!dock::areaAllowed(bar.m_allowed, edge)) {
      continue;
    }

    const bool vertical = side(edge);
    auto insert = order.end();
    bool hit = false;
    for (auto it = order.begin(); it != order.end(); ++it) {
      auto* other = *it;
      if (!other->isVisible() || other->isFloating() || other->dockArea() != edge) {
        continue;
      }

      const auto& r = other->geometry();
      if (vertical ? point.x < r.x || point.x >= r.right() : point.y < r.y || point.y >= r.bottom()) {
        continue;
      }

      hit = true;
      const auto center = util::rectCenter(r);
      if (vertical ? point.y < center.y : point.x < center.x) {
        insert = it;
        break;
      }

      insert = it + 1;
    }

    if (!hit && !bar.strip(edge).contains(point)) {
      continue;
    }

    bar.m_insertIndex = static_cast<size_t>(insert - order.begin());
    order.insert(insert, &bar);
    std::vector<Slot> slots;
    (void)arrange(order, slots, &bar, edge);
    const auto slot = std::ranges::find(slots, &bar, &Slot::bar);
    if (slot == slots.end() || slot->bounds.width <= 0 || slot->bounds.height <= 0) {
      return false;
    }

    bar.m_preview = slot->bounds;
    bar.m_target = edge;
    return true;
  }

  return false;
}

void ToolBarManager::commit(ToolBar& bar) {
  std::erase(m_order, &bar);
  m_order.insert(m_order.begin() + util::min(bar.m_insertIndex, m_order.size()), &bar);
}

bool ToolBarManager::handleEvent(render::Renderer& renderer, const render::InputEvent& event) {
  using enum render::InputEventType;
  for (const auto& bar : m_owned) {
    if (bar->handleEvent(renderer, event)) {
      return true;
    }
  }

  const Vec2 point{event.x, event.y};
  for (auto* bar : m_order) {
    if (bar->isFloating() || !bar->isVisible()) {
      continue;
    }

    if (event.type == MouseMove) {
      bar->handleMouseMove(point);
    } else if (event.type == MouseDown && event.button == 1 && bar->handleClick(point)) {
      return true;
    }
  }

  return false;
}

void ToolBarManager::pollFloatingEvents() {
  for (const auto& bar : m_owned) {
    bar->pollFloatingEvents();
  }
}

void ToolBarManager::redock() {
  for (const auto& bar : m_owned) {
    bar->redock();
  }
}

void ToolBarManager::render(render::Renderer& renderer, const Theme& theme) {
  for (auto* bar : m_order) {
    bar->render(renderer, theme);
  }
}

void ToolBarManager::renderPreview(render::Renderer& renderer, const Theme& theme) {
  for (auto* bar : m_order) {
    bar->renderPreview(renderer, theme);
  }
}

void ToolBarManager::renderFloating(render::Renderer& renderer, const Theme& theme, bool present) {
  for (auto* bar : m_order) {
    bar->renderFloating(renderer, theme, present);
  }
}
} // namespace glacier
