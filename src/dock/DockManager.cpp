#include "glacier/dock/DockManager.hpp"
#include "glacier/util/Utilities.hpp"
#include "render/PopupOwnerPriv.hpp"

#include <algorithm>
#include <charconv>
#include <string>

namespace glacier::dock {

DockManager::DockManager(WindowManager* windowManager, Object* parent)
: Object(parent, "DockManager") {
  setWindowManager(windowManager);
}

DockManager::~DockManager() {
  WindowManager* wm = m_windowManager;
  if (wm) {
    std::vector<render::RenderWindow*> toClose;
    toClose.reserve(m_floatingWindows.size());
    for (const auto& [dock, win] : m_floatingWindows) {
      (void)dock;
      if (win) {
        toClose.push_back(win);
      }
    }

    m_floatingWindows.clear();
    clearWindowManagerBinding();
    for (render::RenderWindow* win : toClose) {
      (void)wm->removeWindow(win);
    }
  }
}

void DockManager::clearWindowManagerBinding() noexcept {
  m_wmDestroyedConn.disconnect();
  m_wmWindowClosedConn.disconnect();
  m_windowManager = nullptr;
}

void DockManager::bindWindowManagerSignals() {
  if (!m_windowManager) {
    return;
  }

  m_wmDestroyedConn = m_windowManager->aboutToClose.connectScoped([this]() {
    m_floatingWindows.clear();
    clearWindowManagerBinding();
  });

  m_wmWindowClosedConn = m_windowManager->windowClosed.connectScoped([this](render::RenderWindow* win) {
    for (auto it = m_floatingWindows.begin(); it != m_floatingWindows.end(); ++it) {
      if (it->second != win) {
        continue;
      }

      auto* dock = it->first;
      m_floatingWindows.erase(it);
      restoreDock(dock);
      break;
    }
  });
}

void DockManager::setWindowManager(WindowManager* windowManager) {
  if (m_windowManager == windowManager) {
    return;
  }

  while (!m_floatingWindows.empty()) {
    detachNativeWindow(m_floatingWindows.begin()->first, true);
  }

  clearWindowManagerBinding();
  m_windowManager = windowManager;
  bindWindowManagerSignals();
  if (m_windowManager) {
    for (auto* dock : docksInArea(DockArea::Floating)) {
      floatDockWidget(dock, dock->floatingBounds());
    }
  }
}

void DockManager::addDockWidget(DockWidget* dock, DockArea area) {
  if (!dock) {
    return;
  }

  if (area == DockArea::Floating) {
    floatDockWidget(dock, dock->floatingBounds());
    return;
  }

  if (m_lifetimes.contains(dock) && dock->area() == area) {
    return;
  }

  place(dock, {area});
}

void DockManager::setFloatingWindowBorders(bool enabled) {
  m_floatingBorders = enabled;
  const auto windows = m_floatingWindows;
  for (const auto& [dock, window] : windows) {
    if (!window || floatingWindowFor(dock) != window || !window->isOpen()) {
      continue;
    }

    window->setBordered(enabled);
    if (window->isBordered() == enabled) {
      continue;
    }

    // Some backends support decorations only at window creation.
    detachNativeWindow(dock, true);
    if (m_lifetimes.contains(dock) && dock->isFloating()) {
      floatDockWidget(dock, dock->floatingBounds());
    }
  }
}

void DockManager::floatDockWidget(DockWidget* dock, const Rect& bounds, WindowManager* windowManager) {
  if (!dock || !areaAllowed(dock->allowedAreas(), DockArea::Floating)) {
    return;
  }

  cancelDrag();
  track(dock);
  if (windowManager && windowManager != m_windowManager) {
    setWindowManager(windowManager);
  }

  if (!dock->isFloating() && dock->area() != DockArea::None) {
    m_lastDockedAreas[dock] = dock->area();
  }

  const Rect clampedBounds{
      bounds.x,
      bounds.y,
      util::max(120.0f, bounds.width),
      util::max(80.0f, bounds.height),
  };

  dock->setFloatingBounds(clampedBounds);
  dock->setArea(DockArea::Floating);
  dock->setGeometry(clampedBounds);
  arrange(m_tree);

  WindowManager* targetWm = windowManager ? windowManager : m_windowManager;
  if (!targetWm) {
    return;
  }

  // Reuse existing open native window if already detached.
  if (auto it = m_floatingWindows.find(dock); it != m_floatingWindows.end()) {
    render::RenderWindow* existing = it->second;
    if (existing && existing->isOpen() && targetWm->contains(existing)) {
      existing->setTitle(std::string(dock->title()));
      existing->setPosition(static_cast<int>(clampedBounds.x), static_cast<int>(clampedBounds.y));
      existing->resize(static_cast<std::uint32_t>(clampedBounds.width), static_cast<std::uint32_t>(clampedBounds.height));
      dock->setGeometry({0, 0, existing->displayMetrics().logicalViewportWidth(), existing->displayMetrics().logicalViewportHeight()});
      dockFloated.emit(dock, existing);
      return;
    }

    m_floatingWindows.erase(it);
  }

  // Spawn a real native OS window via WindowManager.
  render::RenderWindow* nativeWin = targetWm->createWindow(render::RenderWindowDesc{
      .title = std::string(dock->title()),
      .width = static_cast<std::uint32_t>(clampedBounds.width),
      .height = static_cast<std::uint32_t>(clampedBounds.height),
      .hasPosition = true,
      .x = static_cast<int>(clampedBounds.x),
      .y = static_cast<int>(clampedBounds.y),
      .vsync = false, // Only the main window should wait for vertical refresh.
      .highDpi = true,
      .hiDpiMode = render::HiDpiMode::Auto,
      .nativeHandle = nullptr,
      .bordered = m_floatingBorders,
  });

  if (nativeWin) {
    m_floatingWindows[dock] = nativeWin;
    if (dock->isMinimized() || !dock->isVisible()) {
      nativeWin->setVisible(false);
    }

    // Set geometry in local window space so content layout matches the OS window immediately.
    dock->setGeometry({0.0f, 0.0f, nativeWin->displayMetrics().logicalViewportWidth(), nativeWin->displayMetrics().logicalViewportHeight()});
    dockFloated.emit(dock, nativeWin);
  }
}

void DockManager::detachNativeWindow(DockWidget* dock, bool syncBoundsFirst) {
  auto it = m_floatingWindows.find(dock);
  if (it == m_floatingWindows.end()) {
    return;
  }

  render::RenderWindow* win = it->second;
  m_floatingWindows.erase(it);
  if (!win) {
    return;
  }

  if (syncBoundsFirst && win->isOpen() && !dock->isMinimized()) {
    const Vec2 pos = win->position();
    dock->setFloatingBounds({pos.x, pos.y, static_cast<float>(win->width()), static_cast<float>(win->height())});
  }

  if (m_windowManager) {
    (void)m_windowManager->removeWindow(win);
  } else {
    win->close();
  }
}

void DockManager::redockWidget(DockWidget* dock, DockArea area) {
  if (!dock || !areaAllowed(dock->allowedAreas(), area)) {
    return;
  }

  if (area == DockArea::Floating) {
    floatDockWidget(dock, dock->floatingBounds());
    return;
  }

  if (auto it = m_tree.find(area); it != m_tree.end() && it->second.find(dock)) {
    cancelDrag();
    detachNativeWindow(dock, true);
    m_lastDockedAreas[dock] = area;
    dock->setArea(area);
    selectDockTab(dock);
    dockRedocked.emit(dock, area);
  } else {
    place(dock, {area});
  }
}

render::RenderWindow* DockManager::floatingWindowFor(const DockWidget* dock) const noexcept {
  if (!dock) {
    return nullptr;
  }

  const auto it = m_floatingWindows.find(const_cast<DockWidget*>(dock));
  return (it != m_floatingWindows.end()) ? it->second : nullptr;
}

bool DockManager::hasNativeFloatingWindow(const DockWidget* dock) const noexcept {
  const render::RenderWindow* win = floatingWindowFor(dock);
  return win != nullptr && win->isOpen();
}

void DockManager::setLeftRatio(float ratio) noexcept {
  m_leftRatio = util::clamp(ratio, 0.08f, 0.45f);
}

void DockManager::setRightRatio(float ratio) noexcept {
  m_rightRatio = util::clamp(ratio, 0.08f, 0.45f);
}

void DockManager::setTopRatio(float ratio) noexcept {
  m_topRatio = util::clamp(ratio, 0.08f, 0.45f);
}

void DockManager::setBottomRatio(float ratio) noexcept {
  m_bottomRatio = util::clamp(ratio, 0.08f, 0.45f);
}

std::vector<DockWidget*> DockManager::docksInArea(DockArea area) const {
  std::vector<DockWidget*> result;
  for (DockWidget* dock : m_docks) {
    if (dock && dock->isVisible() && dock->area() == area) {
      result.push_back(dock);
    }
  }

  return result;
}

bool DockManager::renderFloatingWindow(DockWidget* dock, render::Renderer& renderer, const Theme& theme, bool presentFrame) {
  if (!dock || !dock->isVisible() || dock->isMinimized() || !dock->isFloating()) {
    return false;
  }

  render::RenderWindow* nativeWin = floatingWindowFor(dock);
  if (!nativeWin || !nativeWin->isOpen()) {
    return false;
  }

  const Rect localBounds{0.0f, 0.0f, nativeWin->displayMetrics().logicalViewportWidth(), nativeWin->displayMetrics().logicalViewportHeight()};
  dock->setGeometry(localBounds);
  auto handle = dock->headerRect(localBounds);
  if (handle.width >= 72.f) {
    handle.width -= 24.f + dock->minimizeButtonRect(localBounds).width;
  }

  nativeWin->setMoveRegion(handle);
  renderer.beginFrame(*nativeWin, theme);
  dock->renderInBounds(renderer, theme, localBounds, false);
  renderer.endFrame(*nativeWin, presentFrame);
  return true;
}

void DockManager::renderFloatingWindows(render::Renderer& renderer, const Theme& theme, bool presentFrame) {
  // Snapshot keys in case signals mutate m_floatingWindows.
  std::vector<DockWidget*> floatingDocks;
  floatingDocks.reserve(m_floatingWindows.size());
  for (const auto& [dock, win] : m_floatingWindows) {
    if (dock && win && win->isOpen()) {
      const bool visible = dock->isVisible() && !dock->isMinimized();
      win->setVisible(visible);
      if (visible) {
        floatingDocks.push_back(dock);
      }
    }
  }

  for (DockWidget* dock : floatingDocks) {
    (void)renderFloatingWindow(dock, renderer, theme, presentFrame);
  }
}

void DockManager::syncFloatingWindows() {
  std::vector<DockWidget*> closedDocks;
  for (const auto& [dock, win] : m_floatingWindows) {
    if (!dock) {
      continue;
    }

    if (!win || !win->isOpen()) {
      closedDocks.push_back(dock);
      continue;
    }

    if (dock->isMinimized()) {
      continue;
    }

    const Vec2 pos = win->position();
    dock->setFloatingBounds({pos.x, pos.y, static_cast<float>(win->width()), static_cast<float>(win->height())});
  }

  for (DockWidget* dock : closedDocks) {
    restoreDock(dock);
  }
}

void DockManager::pollFloatingWindowEvents(const std::function<void(DockWidget*, const render::InputEvent&)>& handler) {
  std::vector<std::pair<DockWidget*, render::RenderWindow*>> snapshot;
  snapshot.reserve(m_floatingWindows.size());
  for (const auto& entry : m_floatingWindows) {
    snapshot.push_back(entry);
  }

  for (const auto& [dock, win] : snapshot) {
    if (!dock || !win || floatingWindowFor(dock) != win) {
      continue;
    }

    bool shouldRedock = !win->isOpen();
    render::InputEvent ev{};
    while (floatingWindowFor(dock) == win && win->pollEvent(ev)) {
      if (ev.type == render::InputEventType::Quit) {
        shouldRedock = true;
        break;
      }

      if (dock->isMinimized() || !dock->isVisible()) {
        continue;
      }

      if (ev.type == render::InputEventType::Resize || ev.type == render::InputEventType::DpiChanged) {
        const Rect cur = dock->floatingBounds();
        dock->setFloatingBounds({cur.x, cur.y, util::max(120.0f, static_cast<float>(ev.width)), util::max(80.0f, static_cast<float>(ev.height))});
        dock->setGeometry({0.0f, 0.0f, win->displayMetrics().logicalViewportWidth(), win->displayMetrics().logicalViewportHeight()});
      } else if (ev.type == render::InputEventType::WindowMoved) {
        const Rect cur = dock->floatingBounds();
        dock->setFloatingBounds({ev.x, ev.y, cur.width, cur.height});
      }

      if (handleEvent(ev, dock)) {
        continue;
      }

      if (handler && m_windowManager != nullptr) {
        const render::detail::PopupScope scope(m_windowManager->device(), *win);
        handler(dock, ev);
      }
    }

    if (shouldRedock && floatingWindowFor(dock) == win) {
      restoreDock(dock);
    }
  }
}

void DockManager::saveLayout(Settings& settings) const {
  saveTree(settings);
  settings.setValue("dock.leftRatio", std::to_string(m_leftRatio));
  settings.setValue("dock.rightRatio", std::to_string(m_rightRatio));
  settings.setValue("dock.topRatio", std::to_string(m_topRatio));
  settings.setValue("dock.bottomRatio", std::to_string(m_bottomRatio));
  settings.setValue("dock.centerRatio", std::to_string(m_centerRatio));
  for (const DockWidget* dock : m_docks) {
    if (!dock) {
      continue;
    }

    const std::string name(dock->objectName());
    settings.setValue("dock.minimized." + name, dock->isMinimized() ? "1" : "0");
    settings.setValue("dock.visible." + name, dock->isVisible() ? "1" : "0");
    if (auto it = m_lastDockedAreas.find(const_cast<DockWidget*>(dock)); it != m_lastDockedAreas.end()) {
      settings.setValue("dock.previous." + name, std::to_string(static_cast<int>(it->second)));
    }

    settings.setValue("dock.area." + name, std::to_string(static_cast<int>(dock->area())));
    const Rect fb = dock->floatingBounds();
    settings.setValue("dock.floatX." + name, std::to_string(fb.x));
    settings.setValue("dock.floatY." + name, std::to_string(fb.y));
    settings.setValue("dock.floatW." + name, std::to_string(fb.width));
    settings.setValue("dock.floatH." + name, std::to_string(fb.height));
  }
}

void DockManager::restoreLayout(const Settings& settings) {
  const auto number = [&](const std::string& key, float fallback) {
    const auto value = settings.value(key);
    float out = 0;
    const auto [ptr, error] = std::from_chars(value.data(), value.data() + value.size(), out);
    return error == std::errc{} && ptr == value.data() + value.size() && std::isfinite(out) && util::abs(out) < 1000000 ? out : fallback;
  };

  setLeftRatio(number("dock.leftRatio", m_leftRatio));
  setRightRatio(number("dock.rightRatio", m_rightRatio));
  setTopRatio(number("dock.topRatio", m_topRatio));
  setBottomRatio(number("dock.bottomRatio", m_bottomRatio));
  m_centerRatio = util::clamp(number("dock.centerRatio", m_centerRatio), .1f, .9f);
  const auto snapshot = m_docks;
  for (auto* dock : snapshot) {
    if (!m_lifetimes.contains(dock)) {
      continue;
    }

    const std::string name(dock->objectName());
    auto fb = dock->floatingBounds();
    fb.x = number("dock.floatX." + name, fb.x);
    fb.y = number("dock.floatY." + name, fb.y);
    fb.width = util::clamp(number("dock.floatW." + name, fb.width), 120.f, 16384.f);
    fb.height = util::clamp(number("dock.floatH." + name, fb.height), 80.f, 16384.f);
    const auto readArea = [&](const std::string& key) {
      const float raw = number(key + name, 0);
      if (raw < 1 || raw > 32 || std::floor(raw) != raw || !util::isPowerOfTwo(static_cast<int>(raw))) {
        return DockArea::None;
      }

      const auto area = static_cast<DockArea>(static_cast<unsigned>(raw));
      return areaAllowed(dock->allowedAreas(), area) ? area : DockArea::None;
    };

    const auto area = readArea("dock.area.");
    if (area == DockArea::Floating) {
      floatDockWidget(dock, fb);
      setDockMinimized(dock, settings.value("dock.minimized." + name) == "1");
      const auto previous = readArea("dock.previous.");
      if (previous != DockArea::Floating && previous != DockArea::None) {
        m_lastDockedAreas[dock] = previous;
      }
    } else if (area != DockArea::None) {
      redockWidget(dock, area);
      dock->setFloatingBounds(fb);
    }

    if (settings.contains("dock.visible." + name)) {
      dock->setVisible(settings.value("dock.visible." + name) == "1");
    }
  }

  cancelDrag();
  restoreTree(settings);
  arrange(m_tree);
}

} // namespace glacier::dock
