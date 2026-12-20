#pragma once
#include "glacier/render/ShaderProgram.hpp"
#include <memory>

namespace glacier::render {
enum class ShaderFormat {
  None,
  OpenGLSpirv,
  VulkanSpirv,
  DXBC,
  MetalFunction
};

struct ShaderBinary {
  ShaderFormat format{};
  std::vector<unsigned> spirv;
  std::vector<std::uint8_t> bytecode;
  // Retains the native MTLFunction for the lifetime of the result.
  std::shared_ptr<void> metalFunction;
  std::string error;
  bool cached{};

  explicit operator bool() const noexcept {
    return format != ShaderFormat::None && error.empty();
  }
};

// Compile a single stage for the requested renderer. SPIR-V entry points are normalized to main.
[[nodiscard]] ShaderBinary compileShader(const ShaderSource& shader, BackendType backend);
} // namespace glacier::render
