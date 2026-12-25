#include "../Shortcut.hpp"
#include "../Surface.hpp"
#include "glacier/core/Image.hpp"
#include "GlfwCursor.hpp"

#ifdef GLACIER_HAVE_VULKAN
#define GLFW_INCLUDE_VULKAN
#endif
#include <GLFW/glfw3.h>

namespace glacier::render {
namespace {
using enum InputEventType;

struct GlfwWindow final : Surface {
  GLFWwindow* win{};

  void report(const char* operation) {
    const char* description{};
    glfwGetError(&description);
    error = description ? std::format("GLFW {} failed: {}", operation, description) : std::format("GLFW {} failed", operation);
  }

  static inline unsigned count = 0;
  static inline unsigned next = 1;

  static GlfwWindow& self(GLFWwindow* w) {
    return *static_cast<GlfwWindow*>(glfwGetWindowUserPointer(w));
  }

  explicit GlfwWindow(const RenderWindowDesc& d, bool gl) {
    if (!glfwInit()) {
      report("initialization");
      return;
    }

    glfwDefaultWindowHints();
    glfwWindowHint(GLFW_CLIENT_API, gl ? GLFW_OPENGL_API : GLFW_NO_API);
#ifdef GLACIER_HAVE_OPENGL
    if (gl) {
      glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
      glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 5);
      glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    }
#endif
    glfwWindowHint(GLFW_DECORATED, d.bordered && !d.popupMenu);
    win = glfwCreateWindow(d.width, d.height, d.title.c_str(), nullptr, nullptr);
    if (!win) {
      report("window creation");
      if (!count) {
        glfwTerminate();
      }

      return;
    }

    ++count;
    id = next++;
#ifdef GLACIER_HAVE_OPENGL
    if (gl) {
      if (!current()) {
        report("context activation");
        return;
      }

      glfwSwapInterval(d.vsync);
    }
#endif
    if (d.hasPosition) {
      position(d.x, d.y);
    }

    connectEvents();
  }

  void connectEvents() {
    glfwSetWindowUserPointer(win, this);
    glfwSetWindowCloseCallback(win, [](auto* w) {
      self(w).events.push_back({.type = Quit});
    });

    glfwSetFramebufferSizeCallback(win, [](auto* w, int, int) {
      self(w).events.push_back({.type = Resize});
    });

    glfwSetWindowContentScaleCallback(win, [](auto* w, float, float) {
      self(w).events.push_back({.type = DpiChanged});
    });

    glfwSetWindowPosCallback(win, [](auto* w, int x, int y) {
      self(w).events.push_back({.type = WindowMoved, .x = float(x), .y = float(y)});
    });

    glfwSetWindowFocusCallback(win, [](auto* w, int f) {
      if (!f) {
        self(w).events.push_back({.type = FocusLost});
      }
    });

    glfwSetCursorEnterCallback(win, [](auto* w, int f) {
      if (!f) {
        self(w).events.push_back({.type = MouseLeave});
      }
    });

    glfwSetCursorPosCallback(win, [](auto* w, double x, double y) {
      self(w).events.push_back({.type = MouseMove,
                                .x = float(x),
                                .y = float(y),
                                .leftButtonHeld = glfwGetMouseButton(w, 0) == GLFW_PRESS,
                                .shift = glfwGetKey(w, GLFW_KEY_LEFT_SHIFT) || glfwGetKey(w, GLFW_KEY_RIGHT_SHIFT),
                                .control = glfwGetKey(w, GLFW_KEY_LEFT_CONTROL) || glfwGetKey(w, GLFW_KEY_RIGHT_CONTROL),
                                .alt = glfwGetKey(w, GLFW_KEY_LEFT_ALT) || glfwGetKey(w, GLFW_KEY_RIGHT_ALT)});
    });

    glfwSetMouseButtonCallback(win, [](auto* w, int b, int a, int mods) {
      double x;
      double y;
      glfwGetCursorPos(w, &x, &y);
      self(w).events.push_back({.type = a == GLFW_PRESS ? MouseDown : MouseUp,
                                .x = float(x),
                                .y = float(y),
                                .button = b == 1   ? 3
                                          : b == 2 ? 2
                                                   : b + 1,
                                .shift = bool(mods & GLFW_MOD_SHIFT),
                                .control = bool(mods & GLFW_MOD_CONTROL),
                                .alt = bool(mods & GLFW_MOD_ALT)});
    });

    glfwSetScrollCallback(win, [](auto* w, double x, double y) {
      auto& event = self(w).events.emplace_back();
      event.type = MouseWheel;
      event.x = float(x);
      event.y = float(y);
      event.shift = glfwGetKey(w, GLFW_KEY_LEFT_SHIFT) || glfwGetKey(w, GLFW_KEY_RIGHT_SHIFT);
      event.alt = glfwGetKey(w, GLFW_KEY_LEFT_ALT) || glfwGetKey(w, GLFW_KEY_RIGHT_ALT);
      event.control = glfwGetKey(w, GLFW_KEY_LEFT_CONTROL) || glfwGetKey(w, GLFW_KEY_RIGHT_CONTROL);
    });

    glfwSetCharCallback(win, [](auto* w, unsigned c) {
      char t[5]{};
      const auto length = c <= 0x7f ? 1 : c <= 0x7ff ? 2 : c <= 0xffff ? 3 : 4;
      for (int i = length - 1; i > 0; --i) {
        t[i] = static_cast<char>(0x80 | (c & 0x3f));
        c >>= 6;
      }

      constexpr unsigned prefix[] = {0, 0, 0xc0, 0xe0, 0xf0};
      t[0] = static_cast<char>(prefix[length] | c);
      self(w).events.push_back({.type = TextInput, .text = t});
    });

    glfwSetKeyCallback(win, [](auto* w, int k, int, int a, int mods) {
      if (a == GLFW_RELEASE) {
        return;
      }

      InputEvent e;
      e.shift = mods & GLFW_MOD_SHIFT;
      e.alt = (mods & GLFW_MOD_ALT) != 0;
#ifdef __APPLE__
      e.control = (mods & GLFW_MOD_SUPER) != 0;
#else
      e.control = (mods & GLFW_MOD_CONTROL) != 0;
#endif
      if (a == GLFW_PRESS && !(mods & (GLFW_MOD_CONTROL | GLFW_MOD_SUPER)) && decodeCharacterShortcut(e, k)) {
        self(w).events.push_back(std::move(e));
        return;
      }

      switch (k) {
      case GLFW_KEY_N:
      case GLFW_KEY_S:
        if (a != GLFW_PRESS || !e.control || (k == GLFW_KEY_N && e.shift) || (mods & GLFW_MOD_ALT))
          return;
        e.type = k == GLFW_KEY_N ? KeyNew : KeySave;
        break;
      case GLFW_KEY_F3:
        if (e.control || (mods & GLFW_MOD_ALT))
          return;
        e.type = KeyFindNext;
        break;
      case GLFW_KEY_A:
      case GLFW_KEY_F:
      case GLFW_KEY_O:
        if (a != GLFW_PRESS || !e.control || e.shift || (mods & GLFW_MOD_ALT))
          return;
        e.type = k == GLFW_KEY_A ? KeySelectAll : k == GLFW_KEY_F ? KeyFind : KeyOpen;
        break;
      case GLFW_KEY_C:
      case GLFW_KEY_X:
      case GLFW_KEY_V:
        if (!e.control || e.shift || (mods & GLFW_MOD_ALT))
          return;
        e.type = k == GLFW_KEY_C ? KeyCopy : k == GLFW_KEY_X ? KeyCut : KeyPaste;
        break;
      case GLFW_KEY_Z:
      case GLFW_KEY_Y:
        if (!e.control || (mods & GLFW_MOD_ALT) || (k == GLFW_KEY_Y && e.shift))
          return;
        e.type = k == GLFW_KEY_Y || e.shift ? KeyRedo : KeyUndo;
        break;
      case GLFW_KEY_MENU:
      case GLFW_KEY_F10:
        e.type = KeyMenu;
        break;
      case GLFW_KEY_HOME:
        e.type = KeyHome;
        break;
      case GLFW_KEY_END:
        e.type = KeyEnd;
        break;
      case GLFW_KEY_UP:
        e.type = KeyUp;
        break;
      case GLFW_KEY_DOWN:
        e.type = KeyDown;
        break;
      case GLFW_KEY_LEFT:
        e.type = KeyLeft;
        break;
      case GLFW_KEY_RIGHT:
        e.type = KeyRight;
        break;
      case GLFW_KEY_TAB:
        e.type = KeyTab;
        break;
      case GLFW_KEY_SPACE:
        e.type = KeySpace;
        break;
      case GLFW_KEY_ENTER:
        e.type = KeyEnter;
        break;
      case GLFW_KEY_DELETE:
        e.type = KeyDelete;
        break;
      case GLFW_KEY_BACKSPACE:
        e.type = KeyBackspace;
        break;
      case GLFW_KEY_ESCAPE:
        e.type = KeyEscape;
        break;
      default:
        return;
      }

      self(w).events.push_back(e);
    });
  }

  GlfwCursor m_pointer;

  void applyCursor(Cursor::Shape shape) override {
    m_pointer.apply(win, shape);
  }

  ~GlfwWindow() {
    if (!win) {
      return;
    }

    m_pointer.release();
    glfwDestroyWindow(win);
    if (!--count) {
      glfwTerminate();
    }
  }

#ifdef GLACIER_HAVE_OPENGL
  bool current() override {
    glfwMakeContextCurrent(win);
    return glfwGetCurrentContext() == win;
  }

  bool setSwapInterval(bool enabled) override {
    if (!current()) {
      return false;
    }

    glfwGetError(nullptr);
    glfwSwapInterval(enabled ? 1 : 0);
    return glfwGetError(nullptr) == GLFW_NO_ERROR;
  }

  void swap() override {
    glfwSwapBuffers(win);
  }
#endif

  bool isAltPressed() const noexcept override {
    return glfwGetWindowAttrib(win, GLFW_FOCUSED) && (glfwGetKey(win, GLFW_KEY_LEFT_ALT) == GLFW_PRESS || glfwGetKey(win, GLFW_KEY_RIGHT_ALT) == GLFW_PRESS);
  }

  void pump() override {
    glfwPollEvents();
  }

  void requestFocus() override {
    if (glfwGetPlatform() == GLFW_PLATFORM_WAYLAND) {
      return;
    }

    if (glfwGetWindowAttrib(win, GLFW_ICONIFIED) == GLFW_TRUE) {
      glfwRestoreWindow(win);
    }

    if (glfwGetWindowAttrib(win, GLFW_FOCUSED) == GLFW_FALSE) {
      glfwFocusWindow(win);
    }
  }

  void show(bool v) override {
    if (v) {
      glfwShowWindow(win);
    } else {
      glfwHideWindow(win);
    }
  }

  void resize(int w, int h) override {
    glfwSetWindowSize(win, w, h);
  }

  void position(int x, int y) override {
    glfwSetWindowPos(win, x, y);
  }

  Vec2 position() override {
    int x = 0;
    int y = 0;
    glfwGetWindowPos(win, &x, &y);
    return {float(x), float(y)};
  }

  void border(bool v) override {
    glfwSetWindowAttrib(win, GLFW_DECORATED, v);
  }

  bool setIcon(const Image& icon) override {
#if defined(__APPLE__)
    return false;
#else
#if GLFW_VERSION_MAJOR > 3 || (GLFW_VERSION_MAJOR == 3 && GLFW_VERSION_MINOR >= 4)
    if (glfwGetPlatform() == GLFW_PLATFORM_WAYLAND) {
      return false;
    }
#endif
    GLFWimage image{int(icon.width()), int(icon.height()), const_cast<unsigned char*>(icon.rgba8().data())};
    glfwGetError(nullptr);
    glfwSetWindowIcon(win, 1, &image);
    return glfwGetError(nullptr) == GLFW_NO_ERROR;
#endif
  }

  void title(const char* t) override {
    glfwSetWindowTitle(win, t);
  }

  DisplayMetrics metrics() override {
    int w;
    int h;
    glfwGetWindowSize(win, &w, &h);
    int p;
    int q;
    glfwGetFramebufferSize(win, &p, &q);
    float s;
    float t;
    glfwGetWindowContentScale(win, &s, &t);
    return DisplayMetrics::computeFromPlatform(w, h, p, q, w ? float(p) / w : 1, s, glfwGetPlatform() == GLFW_PLATFORM_WAYLAND ? PlatformKind::Wayland : PlatformKind::X11, HiDpiMode::Auto);
  }

#ifdef GLACIER_HAVE_VULKAN
  std::vector<const char*> extensions() override {
    unsigned n;
    auto a = glfwGetRequiredInstanceExtensions(&n);
    if (!a) {
      report("Vulkan extensions");
      return {};
    }

    return {a, a + n};
  }

  uint64_t createSurface(void* i) override {
    VkSurfaceKHR s{};
    if (glfwCreateWindowSurface(VkInstance(i), win, nullptr, &s)) {
      report("Vulkan surface");
      return {};
    }

    return uint64_t(s);
  }
#endif
};

} // namespace

std::unique_ptr<Surface> createGlfwWindow(const RenderWindowDesc& desc, bool openGL) {
  return std::make_unique<GlfwWindow>(desc, openGL);
}
} // namespace glacier::render
