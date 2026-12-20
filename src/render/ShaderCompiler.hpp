#pragma once
#include <string>
#include <vector>

namespace glacier::render {
enum class ShaderTarget { OpenGL, Vulkan, DirectX, Metal };
enum class ShaderStageKind { Vertex, Fragment };
struct CompiledShader {
  std::string source;
  std::vector<unsigned> spirv;
  bool cached = false;
};

CompiledShader compileShader(ShaderStageKind stage, ShaderTarget target);
} // namespace glacier::render
