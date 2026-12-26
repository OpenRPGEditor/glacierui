#include "glacier/render/RenderTypes.hpp"
#include "ShaderCompiler.hpp"
#include <iostream>

int main() {
  const glacier::render::ShaderSource basic[] = {
      {glacier::render::ShaderStage::Vertex, "float4 position(float4 p: POSITION) : SV_Position {return p;}", "position", glacier::render::ShaderLanguage::HLSL},
      {glacier::render::ShaderStage::Fragment, "Texture2D image : register(t0); SamplerState state : register(s0); float4 main(float2 uv : TEXCOORD0) : SV_Target {return image.Sample(state, uv);}",
       "main", glacier::render::ShaderLanguage::HLSL},
      {glacier::render::ShaderStage::Compute, "RWStructuredBuffer<uint> data : register(u0); [numthreads(1,1,1)] void main(uint3 id: SV_DispatchThreadID) {data[id.x]=1;}", "main",
       glacier::render::ShaderLanguage::HLSL},
      {glacier::render::ShaderStage::Fragment, "#version 450\nlayout(location=0) out vec4 color;void main(){color=vec4(1);}"},
  };

  for (const auto backend : {glacier::render::BackendType::OpenGL, glacier::render::BackendType::Vulkan
#ifdef _WIN32
                             ,
                             glacier::render::BackendType::Direct3D11, glacier::render::BackendType::Direct3D12
#endif
#ifdef __APPLE__
                             ,
                             glacier::render::BackendType::Metal
#endif
       }) {
    for (const auto& source : basic) {
      const auto result = glacier::render::compileShader(source, backend);
      if (!result) {
        std::cerr << int(backend) << " " << int(source.stage) << " " << result.error << '\n';
        return 6;
      }

      if (backend == glacier::render::BackendType::Metal) {
        if (!result.metalFunction) {
          return 7;
        }
      } else if (backend == glacier::render::BackendType::Direct3D11 || backend == glacier::render::BackendType::Direct3D12) {
        if (result.bytecode.size() < 4 || std::string_view(reinterpret_cast<const char*>(result.bytecode.data()), 4) != "DXBC") {
          return 8;
        }
      } else {
        if (result.spirv.empty() || result.spirv[0] != 0x07230203) {
          return 9;
        }

        const auto cached = glacier::render::compileShader(source, backend);
        if (!cached.cached || cached.spirv != result.spirv) {
          return 10;
        }
      }
    }
  }

  glacier::render::ShaderSource metal{glacier::render::ShaderStage::Fragment, "#include <metal_stdlib>\nfragment metal::float4 color(){return metal::float4(1);}", "color",
                                      glacier::render::ShaderLanguage::MSL};
  for (const auto backend : {
           glacier::render::BackendType::OpenGL,
           glacier::render::BackendType::Vulkan,
           glacier::render::BackendType::Direct3D11,
           glacier::render::BackendType::Direct3D12,
           glacier::render::BackendType::Unavailable,
           glacier::render::BackendType::Null,
       }) {
    const auto result = glacier::render::compileShader(metal, backend);
    if (result || !result.error.contains("MSL") || result.cached) {
      return 11;
    }
  }
#ifdef __APPLE__
  if (!glacier::render::compileShader(metal, glacier::render::BackendType::Metal)) {
    return 12;
  }
#endif
  auto invalid = basic[0];
  invalid.entryPoint = "missing";
  if (glacier::render::compileShader(invalid, glacier::render::BackendType::Vulkan)) {
    return 13;
  }

  invalid.code = "invalid input";
  if (glacier::render::compileShader(invalid, glacier::render::BackendType::Vulkan)) {
    return 14;
  }

  for (auto stage : {glacier::render::ShaderStageKind::Vertex, glacier::render::ShaderStageKind::Fragment}) {
    for (auto target : {glacier::render::ShaderTarget::OpenGL, glacier::render::ShaderTarget::Vulkan, glacier::render::ShaderTarget::Metal, glacier::render::ShaderTarget::DirectX}) {
      const auto shader = glacier::render::compileShader(stage, target);
      if (shader.spirv.empty() || shader.spirv.front() != 0x07230203 || shader.source.empty()) {
        return 1;
      }

      if (target == glacier::render::ShaderTarget::DirectX && !shader.source.contains("SV_")) {
        return 2;
      }

      if (target == glacier::render::ShaderTarget::Metal && !shader.source.contains("metal_stdlib")) {
        return 3;
      }

      const auto cached = glacier::render::compileShader(stage, target);
      if (!cached.cached || cached.spirv != shader.spirv || cached.source != shader.source) {
        return 4;
      }
    }
  }

  return 0;
}
