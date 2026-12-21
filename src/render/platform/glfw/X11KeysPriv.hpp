#ifndef GLACIER_RENDER_PLATFORM_GLFW_X11KEYS_HPP
#define GLACIER_RENDER_PLATFORM_GLFW_X11KEYS_HPP

#include <GLFW/glfw3.h>
#define GLFW_EXPOSE_NATIVE_X11
#include <GLFW/glfw3native.h>
#include <utility>
#include <X11/extensions/XKB.h>
#include <X11/extensions/XKBstr.h>
#include <X11/keysym.h>
#include <X11/X.h>
#include <X11/XKBlib.h>

namespace glacier::render::x11 {

// GLFW presents a dead grave and a printable grave with the same name.
// XKB retains the distinction in its cached keymap. Only ask the server
// for the active group if the groups disagree on composition.
inline bool deadKey(int scan, bool shift, bool altGr) {
  if (glfwGetPlatform() != GLFW_PLATFORM_X11 || !std::in_range<KeyCode>(scan)) {
    return false;
  }

  auto* display = glfwGetX11Display();
  if (display == nullptr) {
    return false;
  }

  const int level = (shift ? 1 : 0) + (altGr ? 2 : 0);
  const auto symbol = [display, scan, level](int group) {
    return XkbKeycodeToKeysym(display, static_cast<KeyCode>(scan), group, level);
  };

  const auto dead = [](KeySym key) {
    return (key >= XK_dead_grave && key <= XK_dead_currency) || (key >= XK_dead_a && key <= XK_dead_greek) || (key >= XK_dead_lowline && key <= XK_dead_longsolidusoverlay);
  };

  const bool first = dead(symbol(0));
  for (int group = 1; group < XkbNumKbdGroups; ++group) {
    const auto key = symbol(group);
    if (key != NoSymbol && first != dead(key)) {
      XkbStateRec state{};
      return XkbGetState(display, XkbUseCoreKbd, &state) == Success && dead(symbol(state.group));
    }
  }

  return first;
}
} // namespace glacier::render::x11

#endif
