#include "GlfwCursor.hpp"
#include <GLFW/glfw3.h>

namespace glacier::render {
void GlfwCursor::apply(GLFWwindow* window, Cursor::Shape shape) {
  if (shape == m_current) {
    return;
  }

  // GLFW has no standard wait or progress cursors.
  static constexpr std::array skTypes{GLFW_ARROW_CURSOR,     GLFW_IBEAM_CURSOR,       GLFW_POINTING_HAND_CURSOR, GLFW_CROSSHAIR_CURSOR,   GLFW_RESIZE_ALL_CURSOR, GLFW_RESIZE_EW_CURSOR,
                                      GLFW_RESIZE_NS_CURSOR, GLFW_RESIZE_NWSE_CURSOR, GLFW_RESIZE_NESW_CURSOR,   GLFW_NOT_ALLOWED_CURSOR, GLFW_ARROW_CURSOR,      GLFW_ARROW_CURSOR};
  static_assert(skTypes.size() == std::tuple_size_v<decltype(m_handles)>);
  const auto index = static_cast<size_t>(shape);
  GLFWcursor* cursor = nullptr;
  if (index < skTypes.size() && skTypes[index] != GLFW_ARROW_CURSOR) {
    auto& handle = m_handles[index];
    if (!handle) {
      handle = glfwCreateStandardCursor(skTypes[index]);
    }

    cursor = handle;
  }

  glfwSetCursor(window, cursor);
  m_current = shape;
}

void GlfwCursor::release() {
  for (auto& handle : m_handles) {
    if (handle) {
      glfwDestroyCursor(handle);
    }

    handle = nullptr;
  }
}
} // namespace glacier::render
