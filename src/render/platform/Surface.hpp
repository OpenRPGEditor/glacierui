#pragma once
#include "glacier/render/RenderDevice.hpp"
#include <deque>

namespace glacier::render {
struct Surface {
  virtual ~Surface() = default;
  virtual DisplayMetrics metrics() = 0;
  virtual void resize(int, int) = 0;
  virtual void title(const char*) = 0;
  virtual bool setIcon(const Image&) = 0;
  virtual void show(bool) = 0;

  virtual void requestFocus() {}

  virtual void applyCursor(Cursor::Shape shape) = 0;
  virtual void position(int, int) = 0;
  virtual Vec2 position() = 0;
  virtual void border(bool) = 0;

  virtual bool isAltPressed() const noexcept {
    return false;
  }

  virtual void pump() = 0;

  virtual void setMoveRegion(Rect) {}

  virtual bool current() {
    return false;
  }

  virtual bool setSwapInterval(bool) {
    return false;
  }

  virtual void swap() {}

  virtual std::vector<const char*> extensions() {
    return {};
  }

  virtual uint64_t createSurface(void*) {
    return 0;
  }

  virtual void* handle() {
    return nullptr;
  }

  std::deque<InputEvent> events;
  unsigned id = 0;
  std::string error;
};

std::unique_ptr<Surface> createSurface(const RendererConfig&, const RenderWindowDesc&, Surface*);
} // namespace glacier::render
