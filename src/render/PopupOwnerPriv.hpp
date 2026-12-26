#ifndef GLACIER_RENDER_POPUP_OWNER_PRIV_HPP
#define GLACIER_RENDER_POPUP_OWNER_PRIV_HPP

#include "glacier/render/platform/RenderWindow.hpp"
#include <memory>
#include <utility>

namespace glacier::render {
class RenderDevice;

namespace detail {
// Events for floating windows are dispatched outside a render pass. Carry
// the originating window only for the duration of its event handler.
class PopupHost {
public:
  struct Reference {
    RenderWindow* window;
  };

  using Handle = std::weak_ptr<Reference>;

  virtual ~PopupHost() = default;
  PopupHost(const PopupHost&) = delete;
  PopupHost(PopupHost&&) = delete;
  PopupHost& operator=(const PopupHost&) = delete;
  PopupHost& operator=(PopupHost&&) = delete;

  [[nodiscard]] virtual Handle reference() const = 0;
  [[nodiscard]] virtual Handle opener() const = 0;

  static Handle track(RenderWindow* window) {
    const auto* host = dynamic_cast<const PopupHost*>(window);
    return host != nullptr ? host->reference() : Handle{};
  }

  static Handle ownerOf(RenderWindow* popup) {
    const auto* host = dynamic_cast<const PopupHost*>(popup);
    return host != nullptr ? host->opener() : Handle{};
  }

  static RenderWindow* resolve(const Handle& handle) {
    const auto ref = handle.lock();
    return ref && ref->window->isOpen() ? ref->window : nullptr;
  }

protected:
  PopupHost() = default;
};

class PopupScope {
public:
  PopupScope(RenderDevice& device, RenderWindow& window)
  : m_device(device)
  , m_window(PopupHost::track(&window))
  , m_previous(std::exchange(currentScope, this)) {}

  PopupScope(const PopupScope&) = delete;
  PopupScope(PopupScope&&) = delete;
  PopupScope& operator=(PopupScope&&) = delete;
  PopupScope& operator=(const PopupScope&) = delete;

  ~PopupScope() {
    currentScope = m_previous;
  }

  static RenderWindow* current(RenderDevice& device) {
    return currentScope != nullptr && &device == &currentScope->m_device ? PopupHost::resolve(currentScope->m_window) : nullptr;
  }

private:
  RenderDevice& m_device;
  PopupHost::Handle m_window;
  PopupScope* m_previous;
  static inline thread_local PopupScope* currentScope{};
};
} // namespace detail
} // namespace glacier::render
#endif
