#include "glacier/core/Image.hpp"
#include "glacier/core/Keyboard.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "render/platform/glfw/GlfwCursor.hpp"
#include "render/platform/glfw/GlfwWindowPriv.hpp"
#include "render/platform/ShortcutPriv.hpp"
#include "render/platform/Surface.hpp"
#include <memory>

#ifdef GLACIER_HAVE_VULKAN
#define GLFW_INCLUDE_VULKAN
#endif
#include <GLFW/glfw3.h>
#include <utility>

#ifdef GLACIER_GLFW_X11_KEYS
#include "render/platform/glfw/GlfwKeysPriv.hpp"
#include "render/platform/glfw/X11KeysPriv.hpp"
#endif

namespace glacier::render {
namespace {
using enum InputEventType;

Key keyPosition(int code) {
  if (code >= GLFW_KEY_F1 && code <= GLFW_KEY_F24) {
    return functionKey(static_cast<unsigned>(1 + code - GLFW_KEY_F1));
  }

  switch (code) {
  case GLFW_KEY_BACKSPACE:
    return Key::Backspace;
  case GLFW_KEY_ESCAPE:
    return Key::Escape;
  case GLFW_KEY_ENTER:
  case GLFW_KEY_KP_ENTER:
    return Key::Enter;
  case GLFW_KEY_TAB:
    return Key::Tab;
  case GLFW_KEY_LEFT:
    return Key::Left;
  case GLFW_KEY_RIGHT:
    return Key::Right;
  case GLFW_KEY_UP:
    return Key::Up;
  case GLFW_KEY_DOWN:
    return Key::Down;
  case GLFW_KEY_HOME:
    return Key::Home;
  case GLFW_KEY_END:
    return Key::End;
  case GLFW_KEY_DELETE:
    return Key::Delete;
  case GLFW_KEY_MENU:
    return Key::Menu;
  case GLFW_KEY_PAGE_UP:
    return Key::PageUp;
  case GLFW_KEY_PAGE_DOWN:
    return Key::PageDown;
  case GLFW_KEY_INSERT:
    return Key::Insert;
  default:
    return code >= 0 ? characterKey(static_cast<unsigned>(code)) : Key::Unknown;
  }
}

Key keySymbol(int scan, Key position) {
  if (position != Key::Unknown && (position < Key::Apostrophe || position > Key::Grave)) {
    return position;
  }

  // Multiple scancodes can share one GLFW key token (e.g. JIS backslash).
  // Query the actual position. A missing label can be an IME mode key.
  const char* label = glfwGetKeyName(GLFW_KEY_UNKNOWN, scan);
  return label == nullptr ? Key::Unknown : characterKey(static_cast<unsigned char>(*label));
}

KeyModifier keyboardModifiers(GLFWwindow* window, int modifiers) {
  const auto mask = static_cast<unsigned>(modifiers);
  KeyModifier flags{};
  if ((mask & GLFW_MOD_SHIFT) != 0) {
    flags |= KeyModifier::Shift;
  }

  if ((mask & GLFW_MOD_ALT) != 0) {
    flags |= KeyModifier::Alt;
  } else if (glfwGetKey(window, GLFW_KEY_RIGHT_ALT) == GLFW_PRESS) {
    // XKB level-three shifts have no GLFW modifier bit. A normal right
    // Alt press sets GLFW_MOD_ALT and remains a conventional shortcut.
    flags |= KeyModifier::AltGr;
  }

#ifdef __APPLE__
  constexpr unsigned primary = GLFW_MOD_SUPER;
  constexpr unsigned secondary = GLFW_MOD_CONTROL;
#else
  constexpr unsigned primary = GLFW_MOD_CONTROL;
  constexpr unsigned secondary = GLFW_MOD_SUPER;
#endif
  if ((mask & primary) != 0) {
    flags |= KeyModifier::Control;
  }

  if ((mask & secondary) != 0) {
    flags |= KeyModifier::Meta;
  }

  return flags;
}

struct GlfwWindow final : Surface {
  GLFWwindow* win{};
  Surface* popupOwner{};
#ifdef GLACIER_GLFW_X11_KEYS
  glfw::Composition composition;
#endif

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

  GlfwWindow(const RenderWindowDesc& options, bool gl, Surface* parent) {
    if (!std::in_range<int>(options.width) || !std::in_range<int>(options.height)) {
      error = "Window dimensions exceed the GLFW coordinate range";
      return;
    }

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
    glfwWindowHint(GLFW_DECORATED, options.bordered && !options.popupMenu ? GLFW_TRUE : GLFW_FALSE);
    win = glfwCreateWindow(static_cast<int>(options.width), static_cast<int>(options.height), options.title.c_str(), nullptr, nullptr);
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

      glfwSwapInterval(options.vsync ? 1 : 0);
    }
#endif
    if (options.popupMenu && parent != nullptr) {
      popupOwner = parent;
    }

    if (options.hasPosition || popupOwner != nullptr) {
      position(options.x, options.y);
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
#ifdef GLACIER_GLFW_X11_KEYS
        self(w).composition.reset();
#endif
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

    glfwSetKeyCallback(win, [](auto* window, int code, int scan, int action, int modifiers) {
      if (action == GLFW_RELEASE) {
        return;
      }

      InputEvent event;
      event.setModifiers(keyboardModifiers(window, modifiers));
      const auto position = keyPosition(code);
#ifdef GLACIER_GLFW_X11_KEYS
      const bool dead = position >= Key::Apostrophe && position <= Key::Grave && x11::deadKey(scan, event.shift, event.altGr);
      if (self(window).composition.consume(position, event.modifiers(), dead)) {
        return;
      }
#endif

      if (decodeKeyPress(event, keySymbol(scan, position), position, action == GLFW_REPEAT)) {
        self(window).events.push_back(std::move(event));
      }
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

  void position(int left, int top) override {
    if (popupOwner != nullptr) {
      if (glfwGetPlatform() == GLFW_PLATFORM_WAYLAND) {
        return;
      }

      const auto origin = popupOwner->position();
      left += static_cast<int>(origin.x);
      top += static_cast<int>(origin.y);
    }

    glfwSetWindowPos(win, left, top);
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

std::unique_ptr<Surface> createGlfwWindow(const RenderWindowDesc& desc, bool openGL, Surface* parent) {
  return std::make_unique<GlfwWindow>(desc, openGL, parent);
}
} // namespace glacier::render
