find_package(glslang CONFIG REQUIRED)
find_package(SDL3_shadercross CONFIG QUIET)
if(NOT TARGET SDL3_shadercross::SDL3_shadercross)
  include(FetchContent)
  enable_language(C)
  set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
  set(SPIRV_CROSS_CLI OFF)
  set(SPIRV_CROSS_ENABLE_TESTS OFF)
  set(SPIRV_CROSS_SKIP_INSTALL OFF)
  set(SPIRV_CROSS_SHARED OFF)
  set(SPIRV_CROSS_STATIC ON)
  set(SDLSHADERCROSS_DXC OFF)
  set(SDLSHADERCROSS_SHARED OFF)
  set(SDLSHADERCROSS_STATIC ON)
  set(SDLSHADERCROSS_SPIRVCROSS_SHARED OFF)
  set(SDLSHADERCROSS_CLI OFF)
  set(SDLSHADERCROSS_INSTALL OFF)
  FetchContent_Declare(spirv_cross
    GIT_REPOSITORY https://github.com/KhronosGroup/SPIRV-Cross.git
    GIT_TAG f11ba9f0b21ba8fc15153d50a2a1ae31ab1cf8f7)
  FetchContent_Declare(shadercross
    GIT_REPOSITORY https://github.com/libsdl-org/SDL_shadercross.git
    GIT_TAG 45ffcfb83004651755c816c196666d0d7456ee63
    GIT_SUBMODULES "")
  FetchContent_MakeAvailable(spirv_cross)
  add_library(spirv_cross_c ALIAS spirv-cross-c)
  FetchContent_MakeAvailable(shadercross)
endif()
target_sources(glacier_ui PRIVATE src/render/ShaderCompiler.cpp)
target_link_libraries(glacier_ui PRIVATE glslang::glslang glslang::SPIRV
  glslang::glslang-default-resource-limits SDL3_shadercross::SDL3_shadercross)
