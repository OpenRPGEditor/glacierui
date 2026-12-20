target_sources(glacier_ui PRIVATE
  src/render/BackendRegistry.cpp
  src/render/backends/null/NullBackend.cpp
  src/render/Renderer.cpp
  src/render/ShaderCache.cpp
  src/render/backends/sdl/SDL3Backend.cpp
  src/render/platform/sdl/SDL3Events.cpp
)
target_include_directories(glacier_ui PRIVATE src/render)

if(GLACIER_WITH_SDL3)
  find_package(SDL3 QUIET)
  if(SDL3_FOUND)
    message(STATUS "GlacierUI: SDL3 found — enabling native SDL3 backend.")
    target_link_libraries(glacier_ui PUBLIC SDL3::SDL3)
    target_compile_definitions(glacier_ui PUBLIC GLACIER_WITH_SDL3=1)
  else()
    message(STATUS "GlacierUI: SDL3 not found — building with headless Null fallback.")
    target_compile_definitions(glacier_ui PUBLIC GLACIER_WITH_SDL3=0)
  endif()
else()
  target_compile_definitions(glacier_ui PUBLIC GLACIER_WITH_SDL3=0)
endif()

if(WIN32)
  target_link_libraries(glacier_ui PRIVATE d3d11 d3d12 d3dcompiler dxgi)
  include(cmake/Shaders.cmake)
  target_compile_definitions(glacier_ui PRIVATE GLACIER_NATIVE NOMINMAX WIN32_LEAN_AND_MEAN)
  target_sources(glacier_ui PRIVATE src/render/Native.cpp src/render/platform/windows/Win32.cpp
    src/render/backends/directx/Direct3D11.cpp src/render/backends/directx/Direct3D12.cpp)
elseif(APPLE)
  include(cmake/Shaders.cmake)
endif()

option(GLACIER_NATIVE_GRAPHICS "Build direct OpenGL and Vulkan renderers on Linux" ON)
if(GLACIER_NATIVE_GRAPHICS AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND GLACIER_WITH_SDL3 AND SDL3_FOUND)
  find_package(Vulkan 1.3 REQUIRED)
  pkg_check_modules(DESKTOP REQUIRED IMPORTED_TARGET glfw3>=3.4 epoxy)
  if(Vulkan_FOUND AND DESKTOP_FOUND)
    include(cmake/Shaders.cmake)
    target_sources(glacier_ui PRIVATE src/render/Native.cpp src/render/platform/Desktop.cpp
      src/render/platform/glfw/GlfwWindow.cpp src/render/platform/sdl/SdlWindow.cpp
      src/render/backends/gl/OpenGL.cpp src/render/backends/vulkan/Vulkan.cpp)
    target_compile_definitions(glacier_ui PRIVATE GLACIER_NATIVE GLACIER_GL_VK)
    target_include_directories(glacier_ui PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
    target_link_libraries(glacier_ui PRIVATE Vulkan::Vulkan PkgConfig::DESKTOP)
  endif()
endif()
