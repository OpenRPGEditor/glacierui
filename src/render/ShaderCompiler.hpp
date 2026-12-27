#pragma once
#include "glacier/render/ShaderCompiler.hpp"

#include "glacier/render/ShaderProgram.hpp"

namespace glacier::render {
enum class ShaderTarget {
  OpenGL,
  Vulkan,
  DirectX,
  Metal,
};

using ShaderStageKind = ShaderStage;

struct CompiledShader {
  std::string source;
  std::vector<unsigned> spirv;
  bool cached = false;
  std::string error;
};

ShaderSource uiShaderSource(ShaderStage stage);
CompiledShader compileShader(ShaderStageKind stage, ShaderTarget target);
#ifdef __APPLE__
ShaderBinary compileMetal(const ShaderSource& shader);
#endif
} // namespace glacier::render
