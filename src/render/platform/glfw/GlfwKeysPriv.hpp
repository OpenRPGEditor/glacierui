#ifndef GLACIER_RENDER_PLATFORM_GLFW_GLFWKEYS_HPP
#define GLACIER_RENDER_PLATFORM_GLFW_GLFWKEYS_HPP

#include "glacier/core/Keyboard.hpp"
#include <utility>

namespace glacier::render::glfw {

// GLFW reports the base letter separately from the composed character.
// Keep the entire sequence in text input and let navigation interrupt it.
class Composition {
public:
  void reset() noexcept {
    m_pending = false;
  }

  [[nodiscard]] bool consume(Key position, KeyModifier modifiers, bool dead) noexcept {
    if (position == Key::Unknown) {
      return false;
    }

    const bool pending = std::exchange(m_pending, false);
    if (position < Key::Space || position > Key::Grave) {
      return false;
    }

    constexpr auto shortcuts = KeyModifier::Control | KeyModifier::Alt | KeyModifier::Meta;
    if ((modifiers & shortcuts) != KeyModifier::NoModifier) {
      return dead;
    }

    m_pending = dead;
    return dead || pending;
  }

private:
  bool m_pending = false;
};
} // namespace glacier::render::glfw

#endif
