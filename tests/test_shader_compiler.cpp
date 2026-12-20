#include "ShaderCompiler.hpp"
#include <iostream>

int main() try {
  using namespace glacier::render;
  const ShaderSource basic[] = {
      {ShaderStage::Vertex, "float4 position(float4 p: POSITION) : SV_Position {return p;}", "position", ShaderLanguage::HLSL},
      {ShaderStage::Fragment, "Texture2D image : register(t0); SamplerState state : register(s0); float4 main(float2 uv : TEXCOORD0) : SV_Target {return image.Sample(state, uv);}", "main",
       ShaderLanguage::HLSL},
      {ShaderStage::Compute, "RWStructuredBuffer<uint> data : register(u0); [numthreads(1,1,1)] void main(uint3 id: SV_DispatchThreadID) {data[id.x]=1;}", "main", ShaderLanguage::HLSL},
      {ShaderStage::Fragment, "#version 450\nlayout(location=0) out vec4 color;void main(){color=vec4(1);}"},
  };
  for (const auto backend : {BackendType::OpenGL, BackendType::Vulkan
#ifdef _WIN32
                             ,
                             BackendType::Direct3D11, BackendType::Direct3D12
#endif
#ifdef __APPLE__
                             ,
                             BackendType::Metal
#endif
       }) {
    for (const auto& source : basic) {
      const auto result = compileShader(source, backend);
      if (!result) {
        std::cerr << int(backend) << " " << int(source.stage) << " " << result.error << '\n';
        return 6;
      }
      if (backend == BackendType::Metal) {
        if (!result.metalFunction)
          return 7;
      } else if (backend == BackendType::Direct3D11 || backend == BackendType::Direct3D12) {
        if (result.bytecode.size() < 4 || std::string_view(reinterpret_cast<const char*>(result.bytecode.data()), 4) != "DXBC")
          return 8;
      } else {
        if (result.spirv.empty() || result.spirv[0] != 0x07230203)
          return 9;
        const auto cached = compileShader(source, backend);
        if (!cached.cached || cached.spirv != result.spirv)
          return 10;
      }
    }
  }
  ShaderSource metal{ShaderStage::Fragment, "#include <metal_stdlib>\nusing namespace metal; fragment float4 color(){return float4(1);}", "color", ShaderLanguage::MSL};
  for (auto backend : {BackendType::OpenGL, BackendType::Vulkan, BackendType::Direct3D11, BackendType::Direct3D12, BackendType::SDL3, BackendType::Null}) {
    const auto result = compileShader(metal, backend);
    if (result || !result.error.contains("MSL") || result.cached)
      return 11;
  }
#ifdef __APPLE__
  if (!compileShader(metal, BackendType::Metal))
    return 12;
#endif
  auto invalid = basic[0];
  invalid.entryPoint = "missing";
  if (compileShader(invalid, BackendType::Vulkan))
    return 13;
  invalid.code = "invalid input";
  if (compileShader(invalid, BackendType::Vulkan))
    return 14;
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
