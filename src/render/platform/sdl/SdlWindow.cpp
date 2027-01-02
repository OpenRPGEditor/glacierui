#include "glacier/core/Device.hpp"
#include "glacier/render/platform/DisplayMetrics.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "render/platform/sdl/SdlKeysPriv.hpp"
#include "render/platform/Surface.hpp"
#include "SdlCursor.hpp"
#include "SdlIcon.hpp"
#include "SdlMoveRegion.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_system.h>
#include <SDL3/SDL_video.h>
#include <string_view>
#ifdef GLACIER_HAVE_VULKAN
#include <SDL3/SDL_vulkan.h>
#include <vulkan/vulkan.h>
#endif

namespace glacier::render {
namespace {
using enum InputEventType;

PlatformKind videoPlatform() {
  const char* driver = SDL_GetCurrentVideoDriver();
  const std::string_view name = driver != nullptr ? driver : "";
  if (name == "offscreen" || name == "dummy") {
    return PlatformKind::Headless;
  }

  if (name == "wayland") {
    return PlatformKind::Wayland;
  }

  if (name == "x11") {
    return PlatformKind::X11;
  }

  return PlatformKind::Unknown;
}

struct SdlWindow final : Surface {
  SdlMoveRegion moveRegion;
  SDL_Window* win{};
  bool video{};
#ifdef GLACIER_HAVE_OPENGL
  SDL_GLContext ctx{};
#endif
  static inline std::unordered_map<unsigned, SdlWindow*> windows;
  // Every native window drains the same SDL event queue.
  static inline sdl::PointerModifiers queued{SDL_KMOD_NONE};

  SdlWindow(const RenderWindowDesc& d, bool gl, Surface* parent) {
    video = SDL_InitSubSystem(SDL_INIT_VIDEO);
    if (!video) {
      error = std::format("SDL video initialization failed: {}", SDL_GetError());
      return;
    }
#ifdef GLACIER_HAVE_OPENGL
    if (gl) {
      SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
      SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 5);
      SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    }
#endif
    SDL_WindowFlags flags = (gl ? SDL_WINDOW_OPENGL : SDL_WINDOW_VULKAN) | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    auto* owner = parent ? static_cast<SdlWindow*>(parent)->win : nullptr;
    if (d.popupMenu && owner) {
      win = SDL_CreatePopupWindow(owner, d.x, d.y, d.width, d.height, flags | SDL_WINDOW_POPUP_MENU);
    } else {
      win = SDL_CreateWindow(d.title.c_str(), d.width, d.height, flags | SDL_WINDOW_RESIZABLE | (d.bordered ? 0 : SDL_WINDOW_BORDERLESS) | (owner ? SDL_WINDOW_UTILITY : 0));
      if (win && owner) {
        SDL_SetWindowParent(win, owner);
      }

      if (win && d.hasPosition) {
        position(d.x, d.y);
      }
    }

    if (!win) {
      error = std::format("SDL window creation failed: {}", SDL_GetError());
      return;
    }
#ifdef GLACIER_HAVE_OPENGL
    if (gl) {
      ctx = SDL_GL_CreateContext(win);
      if (!ctx) {
        error = std::format("SDL context creation failed: {}", SDL_GetError());
        return;
      }

      SDL_GL_SetSwapInterval(d.vsync);
    }
#endif
    id = SDL_GetWindowID(win);
    if (windows.empty()) {
      queued = sdl::PointerModifiers(SDL_GetModState());
    }

    windows[id] = this;
    SDL_StartTextInput(win);
  }

  SdlCursor m_pointer;

  void applyCursor(Cursor::Shape shape) override {
    m_pointer.apply(win, shape);
  }

  ~SdlWindow() {
    m_pointer.release();
    windows.erase(id);
#ifdef GLACIER_HAVE_OPENGL
    if (ctx) {
      SDL_GL_DestroyContext(ctx);
    }
#endif
    if (win) {
      SDL_DestroyWindow(win);
    }

    if (video) {
      SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }
  }

#ifdef GLACIER_HAVE_OPENGL
  bool current() override {
    return SDL_GL_MakeCurrent(win, ctx);
  }

  bool setSwapInterval(bool enabled) override {
    return current() && SDL_GL_SetSwapInterval(enabled ? 1 : 0);
  }

  void swap() override {
    if (!SDL_GL_SwapWindow(win)) {
      error = std::format("SDL swap failed: {}", SDL_GetError());
    }
  }
#endif

  void requestFocus() override {
    const auto* driver = SDL_GetCurrentVideoDriver();
    if (driver != nullptr && std::string_view(driver) == "wayland") {
      return;
    }

    if ((SDL_GetWindowFlags(win) & SDL_WINDOW_MINIMIZED) != 0) {
      SDL_RestoreWindow(win);
    }

    if (SDL_GetKeyboardFocus() != win) {
      SDL_RaiseWindow(win);
    }
  }

  void show(bool v) override {
    if (v) {
      SDL_ShowWindow(win);
    } else {
      SDL_HideWindow(win);
    }
  }

  void resize(int w, int h) override {
    SDL_SetWindowSize(win, w, h);
  }

  void position(int x, int y) override {
    SDL_SetWindowPosition(win, x, y);
  }

  Vec2 position() override {
    int x = 0;
    int y = 0;
    SDL_GetWindowPosition(win, &x, &y);
    return {float(x), float(y)};
  }

  void setMoveRegion(Rect region) override {
    moveRegion.update(win, region);
  }

  void border(bool v) override {
    SDL_SetWindowBordered(win, v);
  }

  bool setIcon(const Image& icon) override {
    return setSdlIcon(win, icon);
  }

  void title(const char* t) override {
    SDL_SetWindowTitle(win, t);
  }

  DisplayMetrics metrics() override {
    int w;
    int h;
    SDL_GetWindowSize(win, &w, &h);
    int p;
    int q;
    SDL_GetWindowSizeInPixels(win, &p, &q);
    auto metrics = DisplayMetrics::computeFromPlatform(w, h, p, q, SDL_GetWindowPixelDensity(win), SDL_GetWindowDisplayScale(win), videoPlatform(), HiDpiMode::Auto);
    const char* driver = SDL_GetCurrentVideoDriver();
    const std::string_view name = driver != nullptr ? driver : "";
    if ((name == "android" || name == "uikit") && !SDL_IsTV()) {
      metrics.device = SDL_IsTablet() ? LayoutDevice::Tablet : LayoutDevice::Phone;
    }

    return metrics;
  }

#ifdef GLACIER_HAVE_VULKAN
  std::vector<const char*> extensions() override {
    unsigned n;
    auto a = SDL_Vulkan_GetInstanceExtensions(&n);
    if (!a) {
      error = std::format("SDL Vulkan setup failed: {}", SDL_GetError());
      return {};
    }

    return {a, a + n};
  }

  uint64_t createSurface(void* i) override {
    VkSurfaceKHR s{};
    if (!SDL_Vulkan_CreateSurface(win, VkInstance(i), nullptr, &s)) {
      error = std::format("SDL Vulkan setup failed: {}", SDL_GetError());
      return {};
    }

    return uint64_t(s);
  }
#endif

  bool isAltPressed() const noexcept override {
    return win && SDL_GetKeyboardFocus() == win && (SDL_GetModState() & SDL_KMOD_ALT);
  }

  void pump() override {
    SDL_Event v;
    while (SDL_PollEvent(&v)) {
      queued.observe(v);

      if (v.type == SDL_EVENT_QUIT) {
        // Owned windows must survive if the application cancels shutdown.
        for (const auto& [windowId, window] : windows) {
          if (SDL_GetWindowParent(window->win) == nullptr) {
            window->events.push_back({.type = Quit});
          }
        }

        continue;
      }

      auto* target = SDL_GetWindowFromEvent(&v);
      if (!target) {
        continue;
      }

      auto it = windows.find(SDL_GetWindowID(target));
      if (it == windows.end()) {
        continue;
      }

      InputEvent e;
      switch (v.type) {
      case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        e.type = Quit;
        break;
      case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        e.type = Resize;
        break;
      case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
        e.type = DpiChanged;
        break;
      case SDL_EVENT_WINDOW_MOVED:
        e.type = WindowMoved;
        e.x = v.window.data1;
        e.y = v.window.data2;
        break;
      case SDL_EVENT_WINDOW_MOUSE_LEAVE:
        e.type = MouseLeave;
        break;
      case SDL_EVENT_WINDOW_FOCUS_LOST:
        e.type = FocusLost;
        break;
      case SDL_EVENT_MOUSE_MOTION:
        e.type = MouseMove;
        e.x = v.motion.x;
        e.y = v.motion.y;
        queued.apply(e);
        e.leftButtonHeld = bool(v.motion.state & SDL_BUTTON_LMASK);
        break;
      case SDL_EVENT_MOUSE_BUTTON_DOWN:
      case SDL_EVENT_MOUSE_BUTTON_UP:
        e.type = v.type == SDL_EVENT_MOUSE_BUTTON_UP ? MouseUp : MouseDown;
        e.x = v.button.x;
        e.y = v.button.y;
        queued.apply(e);
        e.button = v.button.button;
        e.clicks = v.button.clicks;
        break;
      case SDL_EVENT_MOUSE_WHEEL:
        e.type = MouseWheel;
        queued.apply(e);
        e.x = v.wheel.x;
        e.y = v.wheel.y;
        break;
      case SDL_EVENT_TEXT_INPUT:
        e.type = TextInput;
        e.text = v.text.text;
        break;
      case SDL_EVENT_KEY_DOWN:
        if (!sdl::decodeKeyDown(v.key, e, SDL_GetKeyFromScancode(v.key.scancode, SDL_KMOD_NONE, false))) {
          continue;
        }

        break;
      default:
        continue;
      }

      it->second->events.push_back(std::move(e));
    }
  }
};
} // namespace

std::unique_ptr<Surface> createSdlWindow(const RenderWindowDesc& desc, bool openGL, Surface* parent) {
  return std::make_unique<SdlWindow>(desc, openGL, parent);
}
} // namespace glacier::render
