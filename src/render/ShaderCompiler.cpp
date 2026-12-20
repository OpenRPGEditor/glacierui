#include "ShaderCompiler.hpp"
#include "glacier/core/Resource.hpp"
#include "ShaderCache.hpp"
#include <cstring>
#include <fstream>
#include <glslang/build_info.h>
#include <glslang/Public/ResourceLimits.h>
#include <glslang/Public/ShaderLang.h>
#include <glslang/SPIRV/GlslangToSpv.h>
#include <memory>
#include <mutex>
#include <SDL3_shadercross/SDL_shadercross.h>
#include <stdexcept>

namespace glacier::render {
namespace {
struct Runtime {
  Runtime() {
    if (!glslang::InitializeProcess())
      throw std::runtime_error("Cannot start glslang");
    if (!SDL_ShaderCross_Init()) {
      glslang::FinalizeProcess();
      throw std::runtime_error(SDL_GetError());
    }
  }
  ~Runtime() {
    SDL_ShaderCross_Quit();
    glslang::FinalizeProcess();
  }
};

std::string readSource(const std::string& path) {
  if (const auto bytes = Resource::read(":/" + path))
    return {bytes->begin(), bytes->end()};
  std::ifstream file(std::filesystem::path(GLACIER_ASSET_ROOT) / path);
  if (!file)
    throw std::runtime_error("Missing shader " + path);
  return {std::istreambuf_iterator<char>(file), {}};
}

std::vector<unsigned> compileModule(const std::string& source, EShLanguage stage, bool gl) {
  glslang::TShader shader(stage);
  const char* input = source.c_str();
  shader.setStrings(&input, 1);
  const auto client = gl ? glslang::EShClientOpenGL : glslang::EShClientVulkan;
  shader.setEnvInput(glslang::EShSourceGlsl, stage, client, gl ? 450 : 100);
  shader.setEnvClient(client, gl ? glslang::EShTargetOpenGL_450 : glslang::EShTargetVulkan_1_0);
  shader.setEnvTarget(glslang::EShTargetSpv, glslang::EShTargetSpv_1_0);
  auto flags = static_cast<EShMessages>(EShMsgSpvRules | (gl ? 0 : EShMsgVulkanRules));
  if (!shader.parse(GetDefaultResources(), 450, false, flags))
    throw std::runtime_error(shader.getInfoLog());
  glslang::TProgram program;
  program.addShader(&shader);
  if (!program.link(flags))
    throw std::runtime_error(program.getInfoLog());
  std::vector<unsigned> result;
  glslang::GlslangToSpv(*program.getIntermediate(stage), result);
  return result;
}
} // namespace

CompiledShader compileShader(ShaderStageKind stage, ShaderTarget target) {
  static std::mutex lock;
  std::lock_guard guard(lock);
  static Runtime runtime;
  const bool vertex = stage == ShaderStageKind::Vertex;
  const std::string path = vertex ? "assets/shaders/ui.vert" : "assets/shaders/ui.frag";
  CompiledShader result;
  result.source = readSource(path);
  const auto version = std::to_string(GLSLANG_VERSION_MAJOR) + "." + std::to_string(GLSLANG_VERSION_MINOR) + "." + std::to_string(GLSLANG_VERSION_PATCH);
  const bool gl = target == ShaderTarget::OpenGL;
  ShaderCache cache(gl ? "spirv-gl" : "spirv-vk", version + path + result.source);
  const auto bytes = cache.load();
  if (bytes.size() >= 20 && bytes.size() % 4 == 0) {
    result.spirv.resize(bytes.size() / 4);
    std::memcpy(result.spirv.data(), bytes.data(), bytes.size());
    result.cached = result.spirv.front() == 0x07230203;
  }
  if (!result.cached) {
    result.spirv = compileModule(result.source, vertex ? EShLangVertex : EShLangFragment, gl);
    cache.store({reinterpret_cast<const uint8_t*>(result.spirv.data()), result.spirv.size() * 4});
  }
  if (target == ShaderTarget::DirectX || target == ShaderTarget::Metal) {
    SDL_ShaderCross_SPIRV_Info info{reinterpret_cast<const Uint8*>(result.spirv.data()), result.spirv.size() * 4, "main",
                                    vertex ? SDL_SHADERCROSS_SHADERSTAGE_VERTEX : SDL_SHADERCROSS_SHADERSTAGE_FRAGMENT, 0};
    auto* text = target == ShaderTarget::Metal ? SDL_ShaderCross_TranspileMSLFromSPIRV(&info) : SDL_ShaderCross_TranspileHLSLFromSPIRV(&info);
    if (!text)
      throw std::runtime_error(SDL_GetError());
    std::unique_ptr<void, decltype(&SDL_free)> owner(text, SDL_free);
    result.source = static_cast<const char*>(text);
    if (target == ShaderTarget::DirectX) {
      // D3D shader model 5.0 uses one register space.
      for (auto pos = result.source.find(", space0"); pos != std::string::npos; pos = result.source.find(", space0"))
        result.source.erase(pos, 8);
    }
  }
  return result;
}
} // namespace glacier::render
