#ifndef GLACIER_GLFW_WINDOW_PRIV_HPP
#define GLACIER_GLFW_WINDOW_PRIV_HPP

#include "glacier/render/platform/RenderWindow.hpp"
#include <memory>

namespace glacier::render {
struct Surface;
std::unique_ptr<Surface> createGlfwWindow(const RenderWindowDesc& desc, bool openGL, Surface* parent);
} // namespace glacier::render

#endif
