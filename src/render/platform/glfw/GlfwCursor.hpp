#pragma once

#include "glacier/core/Cursor.hpp"
#include <array>

struct GLFWwindow;
struct GLFWcursor;

namespace glacier::render {
class GlfwCursor {
public:
  void apply(GLFWwindow* window, Cursor::Shape shape);
  void release();

private:
  std::array<GLFWcursor*, 12> m_handles{};
  Cursor::Shape m_current = Cursor::Shape::Arrow;
};
} // namespace glacier::render
