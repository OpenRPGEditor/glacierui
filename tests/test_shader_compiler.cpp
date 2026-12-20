#include "ShaderCompiler.hpp"
#include <iostream>

int main() try {
  using namespace glacier::render;
  for (auto stage : {ShaderStageKind::Vertex, ShaderStageKind::Fragment}) {
    for (auto target : {ShaderTarget::OpenGL, ShaderTarget::Vulkan, ShaderTarget::Metal, ShaderTarget::DirectX}) {
      const auto shader = compileShader(stage, target);
      if (shader.spirv.empty() || shader.spirv.front() != 0x07230203 || shader.source.empty())
        return 1;
      if (target == ShaderTarget::DirectX && !shader.source.contains("SV_"))
        return 2;
      if (target == ShaderTarget::Metal && !shader.source.contains("metal_stdlib"))
        return 3;
      const auto cached = compileShader(stage, target);
      if (!cached.cached || cached.spirv != shader.spirv || cached.source != shader.source)
        return 4;
    }
  }
  return 0;
} catch (const std::exception& error) {
  std::cerr << error.what() << '\n';
  return 5;
}
