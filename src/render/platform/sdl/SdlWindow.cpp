#include "../Surface.hpp"
#include "SdlCursor.hpp"
#include "SdlMoveRegion.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <vulkan/vulkan.h>

namespace glacier::render {
namespace {
using enum InputEventType;

struct SdlWindow final : Surface {
  SdlMoveRegion moveRegion;
  SDL_Window* win;
  SDL_GLContext ctx{};
  static inline std::unordered_map<unsigned, SdlWindow*> windows;

  SdlWindow(const RenderWindowDesc& d, bool gl, Surface* parent) {
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
      throw std::runtime_error(SDL_GetError());
    }
    if (gl) {
      SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
      SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 5);
      SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    }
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
      std::string error = SDL_GetError();
      SDL_QuitSubSystem(SDL_INIT_VIDEO);
      throw std::runtime_error(error);
    }
    if (gl) {
      ctx = SDL_GL_CreateContext(win);
      if (!ctx) {
        std::string error = SDL_GetError();
        SDL_DestroyWindow(win);
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        throw std::runtime_error(error);
      }
      SDL_GL_SetSwapInterval(d.vsync);
    }
    id = SDL_GetWindowID(win);
    windows[id] = this;
    SDL_StartTextInput(win);
  }

  SdlCursor m_pointer;
  void applyCursor(Cursor::Shape shape) override { m_pointer.apply(win, shape); }

  ~SdlWindow() {
    m_pointer.release();
    windows.erase(id);
    if (ctx) {
      SDL_GL_DestroyContext(ctx);
    }
    SDL_DestroyWindow(win);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
  }

  void current() override { SDL_GL_MakeCurrent(win, ctx); }

  bool setSwapInterval(bool enabled) override {
    current();
    return SDL_GL_SetSwapInterval(enabled ? 1 : 0);
  }

  void swap() override { SDL_GL_SwapWindow(win); }

  void show(bool v) override {
    if (v) {
      SDL_ShowWindow(win);
    } else {
      SDL_HideWindow(win);
    }
  }

  void resize(int w, int h) override { SDL_SetWindowSize(win, w, h); }

  void position(int x, int y) override { SDL_SetWindowPosition(win, x, y); }

  Vec2 position() override {
    int x = 0, y = 0;
    SDL_GetWindowPosition(win, &x, &y);
    return {float(x), float(y)};
  }

  void setMoveRegion(Rect region) override { moveRegion.update(win, region); }

  void border(bool v) override { SDL_SetWindowBordered(win, v); }

  void title(const char* t) override { SDL_SetWindowTitle(win, t); }

  DisplayMetrics metrics() override {
    int w, h, p, q;
    SDL_GetWindowSize(win, &w, &h);
    SDL_GetWindowSizeInPixels(win, &p, &q);
    return DisplayMetrics::computeFromPlatform(w, h, p, q, SDL_GetWindowPixelDensity(win), SDL_GetWindowDisplayScale(win),
                                               std::string_view(SDL_GetCurrentVideoDriver()) == "wayland" ? PlatformKind::Wayland : PlatformKind::X11, HiDpiMode::Auto);
  }

  std::vector<const char*> extensions() override {
    unsigned n;
    auto a = SDL_Vulkan_GetInstanceExtensions(&n);
    if (!a) {
      throw std::runtime_error(SDL_GetError());
    }
    return {a, a + n};
  }

  uint64_t createSurface(void* i) override {
    VkSurfaceKHR s{};
    if (!SDL_Vulkan_CreateSurface(win, VkInstance(i), nullptr, &s)) {
      throw std::runtime_error(SDL_GetError());
    }
    return uint64_t(s);
  }

  void pump() override {
    SDL_Event v;
    while (SDL_PollEvent(&v)) {
      if (v.type == SDL_EVENT_QUIT) {
        for (auto& [key, w] : windows) {
          w->events.push_back({.type = Quit});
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
        e.leftButtonHeld = bool(v.motion.state & SDL_BUTTON_LMASK);
        break;
      case SDL_EVENT_MOUSE_BUTTON_DOWN:
      case SDL_EVENT_MOUSE_BUTTON_UP:
        e.type = v.type == SDL_EVENT_MOUSE_BUTTON_UP ? MouseUp : MouseDown;
        e.x = v.button.x;
        e.y = v.button.y;
        e.button = v.button.button;
        e.clicks = v.button.clicks;
        break;
      case SDL_EVENT_MOUSE_WHEEL:
        e.type = MouseWheel;
        e.x = v.wheel.x;
        e.y = v.wheel.y;
        break;
      case SDL_EVENT_TEXT_INPUT:
        e.type = TextInput;
        e.text = v.text.text;
        break;
      case SDL_EVENT_KEY_DOWN:
        e.shift = v.key.mod & SDL_KMOD_SHIFT;
        switch (v.key.key) {
        case SDLK_F10:
          e.type = KeyMenu;
          break;
        case SDLK_HOME:
          e.type = KeyHome;
          break;
        case SDLK_END:
          e.type = KeyEnd;
          break;
        case SDLK_UP:
          e.type = KeyUp;
          break;
        case SDLK_DOWN:
          e.type = KeyDown;
          break;
        case SDLK_LEFT:
          e.type = KeyLeft;
          break;
        case SDLK_RIGHT:
          e.type = KeyRight;
          break;
        case SDLK_TAB:
          e.type = KeyTab;
          break;
        case SDLK_SPACE:
          e.type = KeySpace;
          break;
        case SDLK_RETURN:
          e.type = KeyEnter;
          break;
        case SDLK_DELETE:
          e.type = KeyDelete;
          break;
        case SDLK_BACKSPACE:
          e.type = KeyBackspace;
          break;
        case SDLK_ESCAPE:
          e.type = KeyEscape;
          break;
        default:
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

std::unique_ptr<Surface> createSdlWindow(const RenderWindowDesc& desc, bool openGL, Surface* parent) { return std::make_unique<SdlWindow>(desc, openGL, parent); }
} // namespace glacier::render
