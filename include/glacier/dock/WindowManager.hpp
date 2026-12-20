#pragma once

#include "glacier/core/Object.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/RenderDevice.hpp"

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

namespace glacier::dock {

// Tracks multiple independent native OS RenderWindows (secondary tool windows,
// detached/floating dock windows) created through the abstracted RenderDevice.
class WindowManager : public Object {
public:
  explicit WindowManager(render::RenderDevice& device, Object* parent = nullptr)
  : Object(parent, "WindowManager")
  , m_device(device) {}

  ~WindowManager() override {
    closeAll();
    aboutToClose.emit();
  }

  render::RenderWindow* createWindow(const render::RenderWindowDesc& desc) {
    auto win = m_device.createWindow(desc);
    if (!win || !win->isOpen()) {
      return nullptr;
    }

    render::RenderWindow* raw = win.get();
    m_windows.push_back(std::move(win));
    windowCreated.emit(raw);
    return contains(raw) ? raw : nullptr;
  }

  bool removeWindow(render::RenderWindow* window) {
    if (!window) {
      return false;
    }

    const auto it = std::find_if(m_windows.begin(), m_windows.end(), [window](const std::unique_ptr<render::RenderWindow>& w) {
      return w.get() == window;
    });

    if (it == m_windows.end()) {
      return false;
    }

    std::unique_ptr<render::RenderWindow> owned = std::move(*it);
    m_windows.erase(it);
    owned->close();
    windowClosed.emit(owned.get());
    owned.reset();
    return true;
  }

  [[nodiscard]] bool contains(const render::RenderWindow* window) const noexcept {
    if (!window) {
      return false;
    }

    return std::any_of(m_windows.begin(), m_windows.end(), [window](const std::unique_ptr<render::RenderWindow>& w) {
      return w.get() == window;
    });
  }

  void closeAll() {
    while (!m_windows.empty()) {
      std::unique_ptr<render::RenderWindow> owned = std::move(m_windows.back());
      m_windows.pop_back();
      if (owned) {
        owned->close();
        windowClosed.emit(owned.get());
      }
    }
  }

  [[nodiscard]] render::RenderDevice& device() noexcept {
    return m_device;
  }

  [[nodiscard]] const render::RenderDevice& device() const noexcept {
    return m_device;
  }

  [[nodiscard]] std::size_t windowCount() const noexcept {
    return m_windows.size();
  }

  [[nodiscard]] const std::vector<std::unique_ptr<render::RenderWindow>>& windows() const noexcept {
    return m_windows;
  }

  Signal<> aboutToClose;
  Signal<render::RenderWindow*> windowCreated;
  Signal<render::RenderWindow*> windowClosed;

private:
  render::RenderDevice& m_device;
  std::vector<std::unique_ptr<render::RenderWindow>> m_windows;
};

} // namespace glacier::dock
