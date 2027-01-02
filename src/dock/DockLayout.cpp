#include "glacier/dock/DockManager.hpp"
#include "glacier/dock/DockWidget.hpp"
#include "glacier/util/Utilities.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>

namespace glacier::dock {
namespace {
constexpr float gkGap = 8.F;
constexpr std::array gkSides{DockArea::Left, DockArea::Right, DockArea::Top, DockArea::Bottom};

bool isSide(DockArea area) {
  return std::ranges::find(gkSides, area) != gkSides.end();
}

bool horizontal(DockArea area) {
  return area == DockArea::Left || area == DockArea::Right;
}

bool leading(DockArea area) {
  return area == DockArea::Left || area == DockArea::Top;
}

void focusPanel(DockWidget& dock, bool focused) {
  dock.setFocused(focused);
  if (auto* content = dock.contentWidget()) {
    content->setFocused(focused && content->isVisible() && content->isEnabled());
  }
}

bool allowed(DockWidget* dock, DockArea area) {
  return dock && (isSide(area) || area == DockArea::Center || area == DockArea::Floating) && areaAllowed(dock->allowedAreas(), area);
}

bool contains(Rect rect, Vec2 point) {
  return rect.width > 0 && rect.height > 0 && rect.contains(point);
}

Rect tabRect(Rect bounds, unsigned index, unsigned count) {
  const float width = bounds.width / static_cast<float>(count);
  return {bounds.x + static_cast<float>(index) * width, bounds.y, width, util::min(bounds.height, DockWidget::skHeaderHeight)};
}
} // namespace

DockManager::Node* DockManager::Node::find(DockWidget* dock) {
  if (std::ranges::find(tabs, dock) != tabs.end()) {
    return this;
  }

  for (auto& child : children) {
    if (auto* found = child.find(dock)) {
      return found;
    }
  }

  return nullptr;
}

void DockManager::Node::erase(DockWidget* dock) {
  std::erase(tabs, dock);
  if (active == dock) {
    active = nullptr;
  }

  for (auto& child : children) {
    child.erase(dock);
  }

  std::erase_if(children, [](const Node& n) {
    return n.tabs.empty() && n.children.empty();
  });

  if (children.size() == 1) {
    auto remaining = std::move(children.front());
    *this = std::move(remaining);
  }
}

DockWidget* DockManager::Node::selected(DockWidget* inserting) const {
  DockWidget* first = nullptr;
  for (auto* dock : tabs) {
    if (dock == inserting || (dock->isVisible() && !dock->isFloating())) {
      if (dock == active) {
        return dock;
      }

      if (!first) {
        first = dock;
      }
    }
  }

  return first;
}

bool DockManager::Node::visible(DockWidget* inserting) const {
  return selected(inserting) || std::ranges::any_of(children, [&](const Node& child) {
           return child.visible(inserting);
         });
}

Rect DockManager::Node::arrange(Rect rect, DockWidget* inserting) {
  bounds = rect;
  divider = {};
  if (children.empty()) {
    if (!inserting) {
      for (auto* dock : tabs) {
        if (!dock->isFloating()) {
          dock->setGeometry(rect);
        }
      }
    }

    return inserting && selected(inserting) == inserting ? rect : Rect{};
  }

  const bool a = children[0].visible(inserting);
  const bool b = children[1].visible(inserting);
  if (!a || !b) {
    return children[a ? 0 : 1].arrange(rect, inserting);
  }

  const float extent = horizontal ? rect.width : rect.height;
  const float bar = util::min(gkGap, extent);
  const float length = (extent - bar) * ratio;
  const auto [before, after] = horizontal ? util::rectSplitHorizontal(rect, length, bar) : util::rectSplitVertical(rect, length, bar);
  divider = horizontal ? Rect{before.right(), rect.y, bar, rect.height} : Rect{rect.x, before.bottom(), rect.width, bar};
  const auto first = children[0].arrange(before, inserting);
  const auto second = children[1].arrange(after, inserting);
  return first.width > 0 ? first : second;
}

DockManager::Node* DockManager::Node::dividerAt(Vec2 point) {
  if (!visible() || !contains(bounds, point)) {
    return nullptr;
  }

  if (contains(divider, point)) {
    return this;
  }

  for (auto& child : children) {
    if (auto* found = child.dividerAt(point)) {
      return found;
    }
  }

  return nullptr;
}

void DockManager::insert(Tree& tree, DockWidget* dock, Drop drop) {
  for (auto& [area, root] : tree) {
    root.erase(dock);
  }

  auto& root = tree[drop.area];
  Node* node = drop.target ? root.find(drop.target) : &root;
  if (!node) {
    node = &root;
  }

  if (drop.target && drop.side == DockArea::Center && node->children.empty()) {
    node->tabs.push_back(dock);
    node->active = dock;
    return;
  }

  Node leaf;
  leaf.tabs = {dock};
  leaf.active = dock;
  if (node->tabs.empty() && node->children.empty()) {
    *node = std::move(leaf);
    return;
  }

  const auto side = isSide(drop.side) ? drop.side : horizontal(drop.area) ? DockArea::Bottom : DockArea::Right;
  Node parent;
  parent.ratio = leading(side) ? drop.fraction : 1.f - drop.fraction;
  parent.horizontal = horizontal(side);
  parent.children.push_back(std::move(*node));
  parent.children.push_back(std::move(leaf));
  if (leading(side)) {
    std::swap(parent.children[0], parent.children[1]);
  }

  *node = std::move(parent);
}

Rect DockManager::arrange(Tree& tree, DockWidget* inserting) {
  if (!inserting) {
    arrangeRestoreStrip();
  }

  Rect available = m_lastWorkspaceBounds;
  Rect preview{};
  for (auto area : {DockArea::Top, DockArea::Bottom, DockArea::Left, DockArea::Right, DockArea::Center}) {
    auto it = tree.find(area);
    if (it == tree.end() || !it->second.visible(inserting)) {
      continue;
    }

    const bool wide = horizontal(area);
    const float extent = wide ? available.width : available.height;
    const float total = wide ? m_lastWorkspaceBounds.width : m_lastWorkspaceBounds.height;
    const float amount = area == DockArea::Left ? m_leftRatio : area == DockArea::Right ? m_rightRatio : area == DockArea::Top ? m_topRatio : m_bottomRatio;
    const float bar = util::min(gkGap, extent * .1f);
    const float length = area == DockArea::Center ? (m_centralWidget ? (extent - bar) * m_centerRatio : extent) : util::min(total * amount, extent - bar);
    const bool start = leading(area) || area == DockArea::Center;
    const float split = start ? length : extent - bar - length;
    const auto [before, after] = wide ? util::rectSplitHorizontal(available, split, bar) : util::rectSplitVertical(available, split, bar);
    it->second.outerDivider =
        wide ? Rect{before.right(), available.y, bar, available.height} : Rect{available.x, before.bottom(), available.width, area == DockArea::Center && !m_centralWidget ? 0.f : bar};
    const Rect candidate = it->second.arrange(start ? before : after, inserting);
    if (candidate.width > 0) {
      preview = candidate;
    }

    available = start ? after : before;
  }

  if (!inserting) {
    m_center = available;
    if (m_centralWidget) {
      m_centralWidget->setGeometry(available);
    }
  }

  return preview;
}

void DockManager::layout(const Rect& bounds) {
  m_workspace = bounds;
  arrange(m_tree);
}

Rect DockManager::restoreButtonRect(const DockWidget* dock) const noexcept {
  for (const auto& [panel, rect] : m_restoreButtons) {
    if (panel == dock) {
      return rect;
    }
  }

  return {};
}

void DockManager::arrangeRestoreStrip() {
  m_lastWorkspaceBounds = m_workspace;
  m_restoreStrip = {};
  m_restoreButtons.clear();
  for (auto* dock : m_docks) {
    if (dock->isMinimized() && dock->isVisible()) {
      m_restoreButtons.emplace_back(dock, Rect{});
    }
  }

  if (m_restoreButtons.empty() || m_workspace.width <= 0 || m_workspace.height <= 0) {
    return;
  }

  const int count = static_cast<int>(m_restoreButtons.size());
  const int across = util::max(1, int(m_workspace.width / 128));
  const int rows = util::min((count + across - 1) / across, util::max(1, int(m_workspace.height / 60)));
  const int columns = (count + rows - 1) / rows;
  const float width = util::min(202.f, m_workspace.width / columns);
  const float height = util::min(30.f, m_workspace.height / rows);
  m_lastWorkspaceBounds.height -= rows * height;
  m_restoreStrip = {m_workspace.x, m_lastWorkspaceBounds.bottom(), m_workspace.width, rows * height};
  for (int i = 0; i < count; ++i) {
    const Rect cell{m_restoreStrip.x + (i % columns) * width, m_restoreStrip.y + (i / columns) * height, width, height};
    m_restoreButtons[i].second = cell.inset(Margins::uniform(util::min(2.f, util::min(width, height) * .1f)));
  }
}

bool DockManager::setDockMinimized(DockWidget* dock, bool minimized) {
  if (!m_lifetimes.contains(dock) || !dock->isFloating()) {
    return false;
  }

  if (dock->isMinimized() == minimized) {
    return true;
  }

  cancelDrag();
  dock->m_minimized = minimized;
  dock->m_hoverMinimize = false;
  if (minimized) {
    focusPanel(*dock, false);
  }

  if (auto* window = floatingWindowFor(dock)) {
    window->setVisible(!minimized && dock->isVisible());
  }

  arrange(m_tree);
  return true;
}

void DockManager::setCentralWidget(Widget* central) {
  m_centralLifetime.disconnect();
  m_centralWidget = central;
  if (central) {
    m_centralLifetime = central->destroyed.connectScoped([this](Object*) {
      m_centralWidget = nullptr;
      m_centralLifetime.disconnect();
    });
  }
}

void DockManager::track(DockWidget* dock) {
  if (m_lifetimes.contains(dock)) {
    return;
  }

  m_docks.push_back(dock);
  m_lifetimes.emplace(dock, dock->destroyed.connectScoped([this, dock](Object*) {
    forget(dock);
  }));
}

void DockManager::forget(DockWidget* dock) {
  cancelDrag();
  for (auto& [area, root] : m_tree) {
    root.erase(dock);
  }

  std::erase(m_docks, dock);
  m_lastDockedAreas.erase(dock);
  m_lifetimes.erase(dock);
  if (!m_restoreButtons.empty()) {
    arrange(m_tree);
  }

  detachNativeWindow(dock, false);
}

void DockManager::removeDockWidget(DockWidget* dock) {
  if (!m_lifetimes.contains(dock)) {
    return;
  }

  focusPanel(*dock, false);
  forget(dock);
  dock->setArea(DockArea::None);
  arrange(m_tree);
}

void DockManager::place(DockWidget* dock, Drop drop) {
  if (!allowed(dock, drop.area)) {
    return;
  }

  track(dock);
  cancelDrag();
  detachNativeWindow(dock, true);
  insert(m_tree, dock, drop);
  m_lastDockedAreas[dock] = drop.area;
  dock->setArea(drop.area);
  arrange(m_tree);
  dockRedocked.emit(dock, drop.area);
}

bool DockManager::splitDockWidget(DockWidget* target, DockWidget* dock, DockArea side, float fraction) {
  if (!std::isfinite(fraction) || fraction <= 0 || fraction >= 1) {
    return false;
  }

  if (!target || target == dock || !m_lifetimes.contains(target) || target->isFloating() || !allowed(dock, target->area()) || (!isSide(side) && side != DockArea::Center)) {
    return false;
  }

  place(dock, {target->area(), target, side, fraction});
  return true;
}

bool DockManager::tabifyDockWidget(DockWidget* target, DockWidget* dock) {
  return splitDockWidget(target, dock, DockArea::Center);
}

bool DockManager::selectDockTab(DockWidget* dock) {
  if (!m_lifetimes.contains(dock) || dock->isFloating()) {
    return false;
  }

  // Visibility callbacks may remove or move the dock. Fetch the leaf afterwards.
  dock->setVisible(true);
  if (!m_lifetimes.contains(dock) || !dock->isVisible() || dock->isFloating()) {
    return false;
  }

  const auto root = m_tree.find(dock->area());
  auto* leaf = root == m_tree.end() ? nullptr : root->second.find(dock);
  if (leaf == nullptr) {
    return false;
  }

  if (auto* previous = leaf->selected(); previous != nullptr && previous != dock) {
    focusPanel(*previous, false);
  }

  leaf->active = dock;
  arrange(m_tree);
  return true;
}

bool DockManager::activateDockWidget(DockWidget* dock) {
  if (!m_lifetimes.contains(dock)) {
    return false;
  }

  if (dock->isFloating()) {
    dock->setVisible(true);
    if (!m_lifetimes.contains(dock) || !dock->isVisible() || !setDockMinimized(dock, false)) {
      return false;
    }

    if (auto* window = floatingWindowFor(dock); window != nullptr && window->isOpen()) {
      window->setVisible(true);
      window->requestFocus();
    }
  } else if (!selectDockTab(dock)) {
    return false;
  }

  if (!isDockActive(dock)) {
    return false;
  }

  for (auto* panel : m_docks) {
    if (panel == dock || panel->isFocused()) {
      focusPanel(*panel, panel == dock);
    }
  }

  return true;
}

bool DockManager::isDockActive(const DockWidget* dock) const {
  if (!m_lifetimes.contains(dock) || !dock->isVisible() || dock->isMinimized()) {
    return false;
  }

  if (dock->isFloating()) {
    return true;
  }

  const auto active = [&](auto&& self, const Node& node) -> bool {
    if (node.selected() == dock) {
      return true;
    }

    for (const auto& child : node.children) {
      if (self(self, child)) {
        return true;
      }
    }

    return false;
  };

  const auto it = m_tree.find(dock->area());
  return it != m_tree.end() && active(active, it->second);
}

void DockManager::restoreDock(DockWidget* dock) {
  const auto last = m_lastDockedAreas.find(dock);
  if (last != m_lastDockedAreas.end() && allowed(dock, last->second)) {
    redockWidget(dock, last->second);
    return;
  }

  for (auto area : {DockArea::Right, DockArea::Left, DockArea::Bottom, DockArea::Top, DockArea::Center}) {
    if (allowed(dock, area)) {
      redockWidget(dock, area);
      return;
    }
  }

  detachNativeWindow(dock, false);
  dock->setVisible(false);
}

void DockManager::cancelDrag() {
  m_pressed = nullptr;
  m_hoverPoint.reset();
  m_resizing = nullptr;
  m_edge = DockArea::None;
  m_dragging = false;
  m_waitingForTarget = false;
  m_animationTarget = {};
  m_drop = {};
  m_preview = {};
  m_indicators.clear();
}

void DockManager::updateDrop(Vec2 point) {
  m_indicators.clear();
  m_drop = {};
  const auto& w = m_lastWorkspaceBounds;
  const float unit = util::min(32.f, util::min(w.width, w.height) / 8.f);
  const auto indicator = [&](Vec2 pos, Drop drop) {
    if (!allowed(m_pressed, drop.area)) {
      return;
    }

    const Rect box{pos.x - unit * .5f, pos.y - unit * .5f, unit, unit};
    m_indicators.emplace_back(box, drop);
    if (contains(box, point)) {
      m_drop = drop;
    }
  };

  const Vec2 center = util::rectCenter(w);
  for (const auto side : gkSides) {
    const float x = side == DockArea::Left ? w.x + unit : side == DockArea::Right ? w.right() - unit : center.x;
    const float y = side == DockArea::Top ? w.y + unit : side == DockArea::Bottom ? w.bottom() - unit : center.y;
    indicator({x, y}, {side});
  }

  if (contains(w, point)) {
    const auto edge = point.y < w.y + unit          ? DockArea::Top
                      : point.y > w.bottom() - unit ? DockArea::Bottom
                      : point.x < w.x + unit        ? DockArea::Left
                      : point.x > w.right() - unit  ? DockArea::Right
                                                    : DockArea::None;
    if (allowed(m_pressed, edge)) {
      m_drop = {edge};
    }

    if (m_drop.area == DockArea::None) {
      // A title drag can approach a panel from the central view or a splitter.
      // Resolve proximity before drawing indicators so adjacent panels never
      // compete for the same release.
      constexpr float reach = DockWidget::skHeaderHeight;
      float nearest = reach * reach;
      DockWidget* target = nullptr;
      for (auto* candidate : m_docks) {
        if (candidate == m_pressed || candidate->isFloating() || !isDockActive(candidate) || !allowed(m_pressed, candidate->area())) {
          continue;
        }

        const auto r = candidate->geometry();
        if (r.width <= 0 || r.height <= 0) {
          continue;
        }

        const Vec2 closest{util::clamp(point.x, r.x, r.right()), util::clamp(point.y, r.y, r.bottom())};
        const auto distance = util::lengthSqr(point - closest);
        if (distance <= nearest) {
          nearest = distance;
          target = candidate;
        }
      }

      if (target) {
        const auto c = util::rectCenter(target->geometry());
        m_drop = {target->area(), target, DockArea::Center};
        indicator(c, m_drop);
        for (const auto side : gkSides) {
          const float d = (leading(side) ? -1.f : 1.f) * (unit + 3.f);
          indicator(c + (horizontal(side) ? Vec2{d, 0} : Vec2{0, d}), {target->area(), target, side});
        }
      }

      if (!target && contains(m_center, point)) {
        indicator(util::rectCenter(m_center), {DockArea::Center});
      }
    }
  }

  if (m_drop.area != DockArea::None) {
    auto tree = m_tree;
    insert(tree, m_pressed, m_drop);
    m_preview = arrange(tree, m_pressed);
  } else if (!m_waitingForTarget && allowed(m_pressed, DockArea::Floating)) {
    const auto& bounds = m_pressed->isFloating() ? m_pressed->floatingBounds() : m_pressed->geometry();
    m_preview = {point.x - m_grab.x, point.y - m_grab.y, util::max(120.f, bounds.width), util::max(80.f, bounds.height)};
  } else {
    m_preview = {};
  }
}

void DockManager::resizeTo(Vec2 point) {
  const Vec2 delta = point - m_start;
  if (m_resizing) {
    const auto& r = m_resizing->bounds;
    const float extent = (m_resizing->horizontal ? r.width : r.height) - gkGap;
    if (extent > 0) {
      m_resizing->ratio = util::clamp(m_initialRatio + (m_resizing->horizontal ? delta.x : delta.y) / extent, .1f, .9f);
    }
  } else {
    const auto& w = m_lastWorkspaceBounds;
    const float dx = delta.x / util::max(1.f, w.width);
    const float dy = delta.y / util::max(1.f, w.height);
    switch (m_edge) {
    case DockArea::Left:
      setLeftRatio(m_initialRatio + dx);
      break;
    case DockArea::Right:
      setRightRatio(m_initialRatio - dx);
      break;
    case DockArea::Top:
      setTopRatio(m_initialRatio + dy);
      break;
    case DockArea::Bottom:
      setBottomRatio(m_initialRatio - dy);
      break;
    case DockArea::Center:
      m_centerRatio = util::clamp(m_initialRatio + delta.y / util::max(1.f, m_tree.at(m_edge).bounds.height + m_center.height), .1f, .9f);
      break;
    default:
      return;
    }
  }

  arrange(m_tree);
}

bool DockManager::handleEvent(const render::InputEvent& event, DockWidget* source) {
  using enum render::InputEventType;
  if (source && source->isMinimized()) {
    return true;
  }

  if (event.type == MouseLeave) {
    for (auto* dock : m_docks) {
      if (source ? source == dock : !hasNativeFloatingWindow(dock)) {
        dock->m_hoverMinimize = false;
      }
    }

    if (!source) {
      m_hoverPoint.reset();
      if (m_waitingForTarget) {
        updateDrop({-1.f, -1.f});
      }
    }

    return false;
  }

  if (event.type == KeyEscape && (m_pressed || m_resizing || m_edge != DockArea::None)) {
    if (m_resizing || m_edge != DockArea::None) {
      resizeTo(m_start);
    }

    cancelDrag();
    return true;
  }

  if (event.type != MouseDown && event.type != MouseMove && event.type != MouseUp) {
    return false;
  }

  // If a release happened outside our windows, never drag on the next hover.
  if (event.type == MouseMove && event.leftButtonHeld == false && !m_waitingForTarget && (m_pressed || m_resizing || m_edge != DockArea::None) &&
      (source ? source == m_pressed : !m_pressed || !m_pressed->isFloating())) {
    cancelDrag();
  }

  const Vec2 local{event.x, event.y};
  if (event.type == MouseMove) {
    for (auto* dock : m_docks) {
      if (source ? source == dock : !hasNativeFloatingWindow(dock)) {
        const auto bounds = source ? dock->geometry() : dock->floatingBounds();
        dock->m_hoverMinimize = dock->isVisible() && !dock->isMinimized() && contains(dock->minimizeButtonRect(bounds), local);
      }
    }
  }

  if (!source && !m_pressed && !m_resizing && m_edge == DockArea::None && contains(m_restoreStrip, local)) {
    m_hoverPoint = local;
    if (event.type == MouseDown && event.button == 1) {
      for (const auto& [panel, rect] : m_restoreButtons) {
        if (panel->isVisible() && contains(rect, local)) {
          return activateDockWidget(panel);
        }
      }
    }

    return true;
  }

  Vec2 p = local;
  if (source) {
    auto* win = floatingWindowFor(source);
    if (!win) {
      return false;
    }

    const auto& metrics = win->displayMetrics();
    // Wayland top-level surfaces have independent coordinate systems. Only
    // events delivered to the workspace can identify a target inside it.
    if (metrics.platform == render::PlatformKind::Wayland) {
      if (source == m_pressed && event.type != MouseDown) {
        if (!m_waitingForTarget && util::lengthSqr(local - m_start) >= 25.f) {
          m_waitingForTarget = true;
          m_dragging = true;
          updateDrop({-1.f, -1.f});
        }

        if (event.type == MouseUp && event.button == 1) {
          finishDrop();
        }

        return true;
      }
    } else {
      const auto scale = metrics.effectiveRenderScale();
      const auto fb = metrics.framebufferScale();
      const auto delta = win->position() - m_windowOrigin;
      p = util::mul(delta + Vec2{local.x * scale.x / fb.x, local.y * scale.y / fb.y}, m_units);
    }
  }

  if (source) {
    m_hoverPoint.reset();
  } else {
    m_hoverPoint = p;
  }

  if (event.type == MouseDown) {
    if (event.button != 1 || m_pressed || m_resizing || m_edge != DockArea::None) {
      return false;
    }

    if (!source) {
      for (auto& [area, node] : m_tree) {
        if (!node.visible()) {
          continue;
        }

        if (auto* split = node.dividerAt(p)) {
          m_start = p;
          m_resizing = split;
          m_initialRatio = split->ratio;
          return true;
        }

        if (contains(node.outerDivider, p)) {
          m_start = p;
          m_edge = area;
          m_initialRatio = area == DockArea::Left     ? m_leftRatio
                           : area == DockArea::Right  ? m_rightRatio
                           : area == DockArea::Top    ? m_topRatio
                           : area == DockArea::Bottom ? m_bottomRatio
                                                      : m_centerRatio;
          return true;
        }
      }
    }

    for (auto* dock : m_docks) {
      if (!isDockActive(dock) || (source ? dock != source : hasNativeFloatingWindow(dock))) {
        continue;
      }

      const auto bounds = dock->isFloating() && !source ? dock->floatingBounds() : dock->geometry();
      if (!contains(dock->headerRect(bounds), local)) {
        continue;
      }

      if (contains(dock->minimizeButtonRect(bounds), local)) {
        return setDockMinimized(dock, true);
      }

      bool toggle = bounds.width >= 72.f && local.x >= bounds.right() - 24.f;
      if (!dock->isFloating()) {
        auto* leaf = m_tree[dock->area()].find(dock);
        if (!leaf) {
          continue;
        }

        std::vector<DockWidget*> tabs;
        for (auto* tab : leaf->tabs) {
          if (tab->isVisible() && !tab->isFloating()) {
            tabs.push_back(tab);
          }
        }

        toggle = toggle && tabs.size() == 1;
        for (unsigned i = 0; i < tabs.size(); ++i) {
          if (contains(tabRect(bounds, i, static_cast<unsigned>(tabs.size())), local)) {
            dock = tabs[i];
            if (!activateDockWidget(dock)) {
              return false;
            }

            break;
          }
        }
      }

      if (toggle || event.clicks >= 2) {
        if (dock->isFloating()) {
          restoreDock(dock);
        } else {
          floatDockWidget(dock, dock->floatingBounds());
        }

        return true;
      }

      m_pressed = dock;
      m_start = p;
      m_grab = local - Vec2{bounds.x, bounds.y};
      return true;
    }

    return false;
  }

  if (event.type == MouseUp && event.button != 1 && event.button != 0) {
    return false;
  }

  if (m_resizing || m_edge != DockArea::None) {
    if (source) {
      return false;
    }

    resizeTo(p);
    if (event.type == MouseUp) {
      cancelDrag();
      m_hoverPoint = p;
    }

    return true;
  }

  if (!m_pressed || (source && source != m_pressed)) {
    return false;
  }

  if (util::lengthSqr(p - m_start) >= 25.f) {
    m_dragging = true;
  }

  if (m_dragging && event.type == MouseMove) {
    updateDrop(p);
  }

  if (event.type == MouseUp) {
    finishDrop();
  }

  return true;
}

void DockManager::finishDrop() {
  auto* dock = m_pressed;
  const auto drop = m_drop;
  const auto preview = m_preview;
  const bool commit = dock && m_dragging && preview.width > 0 && preview.height > 0;
  cancelDrag();
  if (!commit) {
    return;
  }

  if (drop.area != DockArea::None) {
    place(dock, drop);
  } else if (m_windowManager) {
    floatDockWidget(dock, {m_windowOrigin.x + preview.x / m_units.x, m_windowOrigin.y + preview.y / m_units.y, preview.width / m_units.x, preview.height / m_units.y});
  } else {
    floatDockWidget(dock, preview);
  }
}

void DockManager::renderIndicators(render::Renderer& renderer, const Theme& theme) {
  if (!m_dragging) {
    return;
  }

  const auto& palette = theme.palette;
  if (m_pressed && m_preview.width > 0 && m_preview.height > 0) {
    if (m_animationTarget != m_preview) {
      m_animationTarget = m_preview;
      m_previewStart = renderer.frameTime();
    }

    const float elapsed = std::chrono::duration<float, std::milli>(renderer.frameTime() - m_previewStart).count();
    const float t = m_drop.area != DockArea::None && renderer.transitionMs() > 0 ? util::saturate(elapsed / renderer.transitionMs()) : 1.f;
    const float inset = (1.f - t) * (1.f - t) * util::min(10.f, .08f * util::min(m_preview.width, m_preview.height));
    auto* content = m_pressed->contentWidget();
    const auto old = content ? content->geometry() : Rect{};
    renderer.beginLayer();
    const auto box = util::rectInset(m_preview, Margins::uniform(inset));
    renderer.pushClipRect(box);
    m_pressed->renderInBounds(renderer, theme, box);
    renderer.popClipRect();
    renderer.endLayer(.6f);
    if (content) {
      content->setGeometry(old);
    }

    renderer.drawRectBorder(m_preview, palette.accent, 2.f, 4.f);
  } else {
    m_animationTarget = {};
  }

  for (const auto& [rect, drop] : m_indicators) {
    const bool hot = drop.area == m_drop.area && drop.target == m_drop.target && drop.side == m_drop.side;
    renderer.drawRect(rect, hot ? palette.accent : palette.surface, palette.accent, 4.f, 1.f);
    auto box = util::rectInset(rect, Margins::uniform(rect.width * .22f));
    const auto ink = hot ? palette.accentText : palette.accent;
    renderer.drawRectBorder(box, ink, 1.f, 1.f);
    const auto side = drop.target ? drop.side : drop.area;
    if (horizontal(side)) {
      box.width *= .45f;
      if (side == DockArea::Right) {
        box.x = rect.right() - (box.x - rect.x) - box.width;
      }
    } else if (isSide(side)) {
      box.height *= .45f;
      if (side == DockArea::Bottom) {
        box.y = rect.bottom() - (box.y - rect.y) - box.height;
      }
    } else {
      box = util::rectInset(box, Margins::uniform(box.width * .2f));
    }

    renderer.drawRectFilled(box, ink, 1.f);
  }
}

void DockManager::renderRestoreStrip(render::Renderer& renderer, const Theme& theme) {
  if (m_restoreButtons.empty() || m_restoreStrip.height <= 0) {
    return;
  }

  const auto& p = theme.palette;
  renderer.drawRectFilled(m_restoreStrip, p.base, 0);
  for (const auto& [dock, rect] : m_restoreButtons) {
    if (!dock->isVisible()) {
      continue;
    }

    const bool hot = m_hoverPoint && contains(rect, *m_hoverPoint);
    if (hot) {
      renderer.requestCursor(Cursor::Shape::Pointer);
    }

    renderer.pushClipRect(rect);
    renderer.drawRect(rect, hot ? p.surfaceHover : p.surface, hot ? p.accent : p.border, theme.metrics.cornerRadius, theme.metrics.borderWidth);
    const auto center = util::rectCenter(rect);
    if (rect.width >= 34) {
      renderer.drawRectBorder({rect.x + 9, center.y - 6, 10, 9}, p.accent, 1.f, 1.f);
      renderer.drawRect({rect.x + 6, center.y - 3, 10, 9}, p.surface, p.accent, 1.f, 1.f);
      const auto pos = util::centerTextInRect(rect, renderer.measureText(dock->title()));
      renderer.drawText({rect.x + 26, pos.y}, dock->title(), p.textPrimary);
    } else {
      renderer.drawRectBorder({center.x - 5, center.y - 4, 10, 8}, p.accent, 1.f, 1.f);
    }

    renderer.popClipRect();
  }
}

void DockManager::render(render::Renderer& renderer, const Theme& theme) {
  auto& win = renderer.window();
  m_windowOrigin = win.position();
  const auto& dm = win.displayMetrics();
  const auto scale = dm.effectiveRenderScale();
  const auto fb = dm.framebufferScale();
  m_units = {fb.x / scale.x, fb.y / scale.y};
  if (m_centralWidget) {
    m_centralWidget->render(renderer, theme);
  }

  if (m_dragging) {
    renderer.requestCursor(Cursor::Shape::Move);
  }

  const auto drawDivider = [&](Rect bar, bool vertical, bool grabbed, Transition<float>& fade) {
    if (bar.width <= 0 || bar.height <= 0) {
      return;
    }

    const auto& palette = theme.palette;
    const bool hover = !m_pressed && !m_resizing && m_edge == DockArea::None && m_hoverPoint && contains(bar, *m_hoverPoint);
    if (hover || grabbed) {
      renderer.requestCursor(vertical ? Cursor::Shape::ResizeHorizontal : Cursor::Shape::ResizeVertical);
    }

    const float intensity = fade.sample(grabbed || hover ? 1.f : 0.f, renderer.frameTime(), grabbed ? 0.f : renderer.transitionMs());
    const Color track = grabbed ? palette.accent : util::colorLerp(palette.windowBg, palette.accent, .55f * intensity);
    renderer.drawRectFilled(bar, track);
    // Fade both edges toward the center without changing the divider bounds.
    const float span = vertical ? bar.width : bar.height;
    const float edge = util::min(4.f, span * .5f);
    const int samples = util::max(1, int(std::round(edge / renderer.pixelSize())));
    const float step = edge / samples;
    for (int i = 0; i < samples; ++i) {
      const float offset = step * i;
      const auto shade = util::colorLerp(track, palette.textPrimary, .04f * (1.f - (offset + step * .5f) / edge));
      for (float pos : {offset, span - offset - step}) {
        renderer.drawRectFilled(vertical ? Rect{bar.x + pos, bar.y, step, bar.height} : Rect{bar.x, bar.y + pos, bar.width, step}, shade);
      }
    }

    const auto center = util::rectCenter(bar);
    const float length = util::min(36.f, (vertical ? bar.height : bar.width) * .5f);
    const float width = util::min(3.f, vertical ? bar.width : bar.height);
    const float w = vertical ? width : length;
    const float h = vertical ? length : width;
    renderer.drawRectFilled({center.x - w * .5f, center.y - h * .5f, w, h}, grabbed ? palette.accentText : util::colorLerp(palette.border, palette.accent, intensity), width * .5f);
  };

  const auto paint = [&](auto&& self, Node& node) -> void {
    if (!node.visible()) {
      return;
    }

    if (!node.children.empty()) {
      for (auto& child : node.children) {
        self(self, child);
      }

      drawDivider(node.divider, node.horizontal, m_resizing == &node, node.dividerHover);
      return;
    }

    auto* active = node.selected();
    renderer.pushClipRect(node.bounds);
    active->render(renderer, theme);
    std::vector<DockWidget*> tabs;
    for (auto* tab : node.tabs) {
      if (!tab->isFloating() && tab->isVisible()) {
        tabs.push_back(tab);
      }
    }

    if (tabs.size() > 1) {
      for (unsigned i = 0; i < tabs.size(); ++i) {
        const auto box = tabRect(node.bounds, i, static_cast<unsigned>(tabs.size()));
        renderer.pushClipRect(box);
        const bool selected = active == tabs[i];
        renderer.drawTitleBar(box, 0.f, selected);
        if (selected) {
          renderer.drawRectFilled({box.x, box.y, box.width, 2.f}, theme.palette.accent);
        }

        const auto title = tabs[i]->title();
        renderer.drawText(util::centerTextInRect(box, renderer.measureText(title), 4.f), title, selected ? theme.palette.textPrimary : theme.palette.textSecondary);
        renderer.popClipRect();
      }
    }

    renderer.popClipRect();
  };

  for (auto& [area, node] : m_tree) {
    paint(paint, node);
    if (node.visible()) {
      drawDivider(node.outerDivider, horizontal(area), m_edge == area, node.outerHover);
    }
  }

  for (auto* dock : m_docks) {
    if (dock->isVisible() && dock->isFloating() && !hasNativeFloatingWindow(dock)) {
      dock->render(renderer, theme);
    }
  }

  renderRestoreStrip(renderer, theme);
  renderIndicators(renderer, theme);
}

void DockManager::saveTree(Settings& settings) const {
  const auto save = [&](auto&& self, const Node& node, const std::string& path) -> void {
    if (node.children.empty()) {
      for (unsigned i = 0; i < node.tabs.size(); ++i) {
        auto* dock = node.tabs[i];
        const std::string key = "dock.node." + std::string(dock->objectName());
        settings.setValue(key, path);
        settings.setValue(key + ".order", std::to_string(i));
        settings.setValue(key + ".active", dock == node.active ? "1" : "0");
      }
    } else {
      const auto prefix = path + (node.horizontal ? "H" : "V") + std::to_string(node.ratio);
      self(self, node.children[0], prefix + "L");
      self(self, node.children[1], prefix + "R");
    }
  };

  for (const auto& [area, node] : m_tree) {
    save(save, node, "");
  }
}

void DockManager::restoreTree(const Settings& settings) {
  const auto key = [](DockWidget* d) {
    return "dock.node." + std::string(d->objectName());
  };

  const auto order = [&](DockWidget* d) {
    const auto str = settings.value(key(d) + ".order");
    unsigned index = 0;
    std::from_chars(str.data(), str.data() + str.size(), index);
    return index;
  };

  auto docks = m_docks;
  std::ranges::stable_sort(docks, {}, order);
  Tree restored;
  for (auto* dock : docks) {
    if (!m_lastDockedAreas.contains(dock)) {
      continue;
    }

    if (!settings.contains(key(dock))) {
      return;
    }

    const auto path = settings.value(key(dock));
    if (path.empty() && settings.value(key(dock) + ".active").empty()) {
      return;
    }

    const auto area = m_lastDockedAreas.at(dock);
    auto* node = &restored[area];
    std::string_view remaining(path);
    for (unsigned depth = 0; !remaining.empty(); ++depth) {
      if (depth >= 128 || !node->tabs.empty() || (remaining.front() != 'H' && remaining.front() != 'V')) {
        return;
      }

      node->horizontal = remaining.front() == 'H';
      const auto* end = remaining.data() + remaining.size();
      const auto [ptr, error] = std::from_chars(remaining.data() + 1, end, node->ratio);
      if (error != std::errc{} || ptr == end || (*ptr != 'L' && *ptr != 'R') || !(node->ratio >= .1f && node->ratio <= .9f)) {
        return;
      }

      node->children.resize(2);
      node = &node->children[*ptr == 'L' ? 0 : 1];
      remaining.remove_prefix(static_cast<std::size_t>(ptr + 1 - remaining.data()));
    }

    if (!node->children.empty()) {
      return;
    }

    node->tabs.push_back(dock);
    if (settings.value(key(dock) + ".active") == "1") {
      node->active = dock;
    }
  }

  cancelDrag();
  m_tree = std::move(restored);
}
} // namespace glacier::dock
