#include "Surface.hpp"

namespace glacier::render {
#ifdef GLACIER_HAVE_GLFW
std::unique_ptr<Surface> createGlfwWindow(const RenderWindowDesc& desc, bool openGL);
#endif
std::unique_ptr<Surface> createSdlWindow(const RenderWindowDesc& desc, bool openGL, Surface* parent);

std::unique_ptr<Surface> createSurface(const RendererConfig& config, const RenderWindowDesc& desc, Surface* parent) {
  const bool openGL = config.backend == BackendType::OpenGL;
  switch (config.provider) {
#ifdef GLACIER_HAVE_GLFW
  case WindowProvider::GLFW:
    return createGlfwWindow(desc, openGL);
#endif
  case WindowProvider::SDL3:
    return createSdlWindow(desc, openGL, parent);
  default:
    throw std::runtime_error("Unsupported window provider");
  }
}
} // namespace glacier::render
