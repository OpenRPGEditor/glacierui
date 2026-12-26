target_sources(glacier_ui PRIVATE
  src/render/BackendRegistry.cpp
  src/render/backends/null/NullBackend.cpp
  src/render/Renderer.cpp
  src/render/ShaderCache.cpp
)
target_include_directories(glacier_ui PRIVATE src/render)

if(GLACIER_WITH_SDL3)
  target_sources(glacier_ui PRIVATE src/widgets/dialogs/file/platform/SdlFileDialog.cpp)
  target_sources(glacier_ui PRIVATE src/render/platform/sdl/SdlCursor.cpp)
  target_link_libraries(glacier_ui PUBLIC SDL3::SDL3)
  target_compile_definitions(glacier_ui PUBLIC GLACIER_WITH_SDL3=1)
else()
  target_sources(glacier_ui PRIVATE src/widgets/dialogs/file/platform/NoNativeFileDialog.cpp)
  target_compile_definitions(glacier_ui PUBLIC GLACIER_WITH_SDL3=0)
endif()

if(WIN32)
  target_link_libraries(glacier_ui PRIVATE d3d11 d3d12 d3dcompiler dxgi)
  include(cmake/Shaders.cmake)
  target_compile_definitions(glacier_ui PRIVATE GLACIER_NATIVE NOMINMAX WIN32_LEAN_AND_MEAN)
  target_sources(glacier_ui PRIVATE src/render/Native.cpp src/render/platform/windows/Win32.cpp src/render/platform/windows/Win32Cursor.cpp
    src/render/backends/directx/Direct3D11.cpp src/render/backends/directx/Direct3D12.cpp)
elseif(APPLE)
  include(cmake/Shaders.cmake)
endif()

option(GLACIER_NATIVE_GRAPHICS "Enable native Linux renderers" ON)
option(GLACIER_WITH_OPENGL "Build the Linux OpenGL renderer" ON)
option(GLACIER_WITH_VULKAN "Build the Linux Vulkan renderer" ON)
set(GLACIER_HAVE_OPENGL OFF)
set(GLACIER_HAVE_VULKAN OFF)
if(GLACIER_NATIVE_GRAPHICS AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND GLACIER_WITH_SDL3)
  if(GLACIER_WITH_OPENGL)
    pkg_check_modules(EPOXY QUIET IMPORTED_TARGET epoxy)
    if(EPOXY_FOUND)
      set(GLACIER_HAVE_OPENGL ON)
      target_sources(glacier_ui PRIVATE src/render/backends/gl/OpenGL.cpp)
      target_compile_definitions(glacier_ui PRIVATE GLACIER_HAVE_OPENGL)
      target_link_libraries(glacier_ui PRIVATE PkgConfig::EPOXY)
    else()
      message(WARNING "GlacierUI: libepoxy unavailable. Disabling the native OpenGL renderer.")
    endif()
  endif()

  if(GLACIER_WITH_VULKAN)
    find_package(Vulkan 1.3 QUIET)
    if(Vulkan_FOUND)
      set(GLACIER_HAVE_VULKAN ON)
      target_sources(glacier_ui PRIVATE src/render/backends/vulkan/Vulkan.cpp)
      target_compile_definitions(glacier_ui PRIVATE GLACIER_HAVE_VULKAN)
      target_link_libraries(glacier_ui PRIVATE Vulkan::Vulkan)
    else()
      message(WARNING "GlacierUI: Vulkan 1.3 unavailable. Disabling the native Vulkan renderer.")
    endif()
  endif()

  if(GLACIER_HAVE_OPENGL OR GLACIER_HAVE_VULKAN)
    include(cmake/Shaders.cmake)
    target_sources(glacier_ui PRIVATE src/render/Native.cpp src/render/platform/Desktop.cpp src/render/platform/sdl/SdlWindow.cpp)
    target_compile_definitions(glacier_ui PRIVATE GLACIER_NATIVE)
    pkg_check_modules(GLFW QUIET IMPORTED_TARGET glfw3>=3.4)
    if(GLFW_FOUND)
      target_sources(glacier_ui PRIVATE src/render/platform/glfw/GlfwWindow.cpp src/render/platform/glfw/GlfwCursor.cpp)
      target_compile_definitions(glacier_ui PRIVATE GLACIER_HAVE_GLFW GLFW_INCLUDE_NONE)
      target_link_libraries(glacier_ui PRIVATE PkgConfig::GLFW)

      # GLFW can be built for Wayland alone. Check for native X11 support
      # in both its headers and its library before using XKB for dead keys.
      find_package(X11 QUIET)
      if(TARGET X11::X11)
        include(CheckCXXSourceCompiles)
        include(CMakePushCheckState)
        cmake_push_check_state(RESET)
        set(CMAKE_REQUIRED_LIBRARIES PkgConfig::GLFW X11::X11)
        check_cxx_source_compiles([=[
          #define GLFW_INCLUDE_NONE
          #include <GLFW/glfw3.h>
          #define GLFW_EXPOSE_NATIVE_X11
          #include <GLFW/glfw3native.h>
          #include <X11/XKBlib.h>
          #include <X11/keysym.h>
          int main() {
            auto* display = glfwGetX11Display();
            XkbStateRec state{};
            return XkbGetState(display, XkbUseCoreKbd, &state) == Success &&
                   XkbKeycodeToKeysym(display, 8, state.group, 0) == XK_dead_longsolidusoverlay;
          }
        ]=] GLACIER_GLFW_X11_KEYS)
        cmake_pop_check_state()
        if(GLACIER_GLFW_X11_KEYS)
          target_compile_definitions(glacier_ui PRIVATE GLACIER_GLFW_X11_KEYS)
          target_link_libraries(glacier_ui PRIVATE X11::X11)
        endif()
      endif()
    else()
      message(STATUS "GlacierUI: GLFW 3.4 unavailable. Using SDL3 windows for native renderers.")
    endif()
  endif()
endif()

if(NOT WIN32 AND NOT APPLE AND NOT GLACIER_HAVE_OPENGL AND NOT GLACIER_HAVE_VULKAN)
  target_sources(glacier_ui PRIVATE src/render/NoShaderCompiler.cpp)
endif()

if(NOT WIN32 AND NOT GLACIER_HAVE_OPENGL AND NOT GLACIER_HAVE_VULKAN)
  message(STATUS "GlacierUI: no native renderer enabled. Only explicitly selected custom and null devices are available.")
endif()
