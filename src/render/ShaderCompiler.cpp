#include "ShaderCompiler.hpp"
#include "glacier/core/Resource.hpp"
#include "ShaderCache.hpp"
#include <cstring>
#include <format>
#include <fstream>
#include <glslang/build_info.h>
#include <glslang/Public/ResourceLimits.h>
#include <glslang/Public/ShaderLang.h>
#if __has_include(<glslang/SPIRV/GlslangToSpv.h>)
#include <glslang/SPIRV/GlslangToSpv.h>
#else
#include <SPIRV/GlslangToSpv.h>
#endif
#include <memory>
#include <mutex>
#include <SDL3_shadercross/SDL_shadercross.h>
#include <spirv_cross_c.h>
#ifdef _WIN32
#include <d3dcompiler.h>
#include <wrl/client.h>
#endif

namespace glacier::render {
namespace {
struct Runtime {
  bool glslangReady = glslang::InitializeProcess();
  bool crossReady = glslangReady && SDL_ShaderCross_Init();

  ~Runtime() {
    if (crossReady) {
      SDL_ShaderCross_Quit();
    }

    if (glslangReady) {
      glslang::FinalizeProcess();
    }
  }
};

std::string readSource(const std::string& path) {
  if (const auto bytes = Resource::read(":/" + path)) {
    return {bytes->begin(), bytes->end()};
  }

  std::ifstream file(std::filesystem::path(GLACIER_ASSET_ROOT) / path);
  if (!file) {
    return {};
  }

  return {std::istreambuf_iterator<char>(file), {}};
}

bool compileModule(CompiledShader& result, const ShaderSource& input, bool gl) {
  const bool hlsl = input.language == ShaderLanguage::HLSL;
  const auto stage = input.stage == ShaderStage::Vertex ? EShLangVertex : input.stage == ShaderStage::Fragment ? EShLangFragment : EShLangCompute;
  const auto identity = std::format("v2/{}/{}/{}/{}/{}/{}/{}/{}", GLSLANG_VERSION_MAJOR, GLSLANG_VERSION_MINOR, GLSLANG_VERSION_PATCH, int(stage), int(input.language), input.entryPoint.size(),
                                    input.entryPoint, input.code);
  ShaderCache cache(gl ? "spirv-gl" : "spirv-vk", identity);
  const auto bytes = cache.load();
  if (bytes.size() >= 20 && bytes.size() % 4 == 0) {
    result.spirv.resize(bytes.size() / 4);
    std::memcpy(result.spirv.data(), bytes.data(), bytes.size());
    if (result.spirv.front() == 0x07230203) {
      result.cached = true;
      return true;
    }
  }

  result.spirv.clear();
  result.cached = false;
  glslang::TShader shader(stage);
  const char* source = input.code.c_str();
  shader.setStrings(&source, 1);
  shader.setEntryPoint("main");
  shader.setSourceEntryPoint(input.entryPoint.c_str());
  shader.setAutoMapLocations(true);
  shader.setAutoMapBindings(true);
  const auto client = gl ? glslang::EShClientOpenGL : glslang::EShClientVulkan;
  shader.setEnvInput(hlsl ? glslang::EShSourceHlsl : glslang::EShSourceGlsl, stage, client, gl ? 450 : 100);
  shader.setEnvClient(client, gl ? glslang::EShTargetOpenGL_450 : glslang::EShTargetVulkan_1_0);
  shader.setEnvTarget(glslang::EShTargetSpv, glslang::EShTargetSpv_1_0);
  const auto flags = static_cast<EShMessages>(EShMsgSpvRules | (gl ? EShMsgDefault : EShMsgVulkanRules) | (hlsl ? EShMsgReadHlsl : EShMsgDefault));
  if (!shader.parse(GetDefaultResources(), 450, false, flags)) {
    result.error = shader.getInfoLog();
    if (result.error.empty()) {
      result.error = "Shader parsing failed";
    }

    return false;
  }

  glslang::TProgram program;
  program.addShader(&shader);
  if (!program.link(flags) || !program.mapIO() || !program.getIntermediate(stage) || std::string_view(program.getInfoLog()).contains("Entry point not found")) {
    result.error = program.getInfoLog();
    if (result.error.empty()) {
      result.error = "Shader linking failed";
    }

    return false;
  }

  glslang::GlslangToSpv(*program.getIntermediate(stage), result.spirv);
  if (result.spirv.empty()) {
    result.error = "No SPIR-V emitted";
    return false;
  }

  cache.store({reinterpret_cast<const uint8_t*>(result.spirv.data()), result.spirv.size() * 4});
  return true;
}

// Translate Vulkan-style HLSL resources to the combined samplers expected by desktop GL.
bool desktopSource(CompiledShader& result) {
  spvc_context context{};
  if (spvc_context_create(&context) != SPVC_SUCCESS) {
    result.error = "Cannot start SPIRV-Cross";
    return false;
  }

  std::unique_ptr<spvc_context_s, decltype(&spvc_context_destroy)> owner(context, spvc_context_destroy);
  spvc_parsed_ir ir{};
  spvc_compiler compiler{};
  spvc_compiler_options options{};
  spvc_variable_id dummy{};
  const char* output{};
  if (spvc_context_parse_spirv(context, result.spirv.data(), result.spirv.size(), &ir) != SPVC_SUCCESS ||
      spvc_context_create_compiler(context, SPVC_BACKEND_GLSL, ir, SPVC_CAPTURE_MODE_TAKE_OWNERSHIP, &compiler) != SPVC_SUCCESS ||
      spvc_compiler_create_compiler_options(compiler, &options) != SPVC_SUCCESS || spvc_compiler_options_set_uint(options, SPVC_COMPILER_OPTION_GLSL_VERSION, 450) != SPVC_SUCCESS ||
      spvc_compiler_install_compiler_options(compiler, options) != SPVC_SUCCESS || spvc_compiler_build_dummy_sampler_for_combined_images(compiler, &dummy) != SPVC_SUCCESS ||
      spvc_compiler_build_combined_image_samplers(compiler) != SPVC_SUCCESS || spvc_compiler_compile(compiler, &output) != SPVC_SUCCESS) {
    result.error = spvc_context_get_last_error_string(context);
    if (result.error.empty()) {
      result.error = "GLSL translation failed";
    }

    return false;
  }

  result.source = output;
  return true;
}

CompiledShader translate(const ShaderSource& input, ShaderTarget target) {
  static std::mutex lock;
  std::lock_guard guard(lock);
  static Runtime runtime;
  CompiledShader result;
  if (!runtime.crossReady) {
    result.error = "Cannot initialize glslang and SDL_shadercross";
    return result;
  }

  const bool gl = target == ShaderTarget::OpenGL;
  const bool hlsl = input.language == ShaderLanguage::HLSL;
  result.source = input.code;
  if (!compileModule(result, input, gl && !hlsl)) {
    return result;
  }

  if (gl && hlsl) {
    if (desktopSource(result)) {
      compileModule(result, {input.stage, result.source}, true);
    }

    return result;
  }

  if (target == ShaderTarget::Metal || target == ShaderTarget::DirectX) {
    const auto stage = input.stage == ShaderStage::Vertex     ? SDL_SHADERCROSS_SHADERSTAGE_VERTEX
                       : input.stage == ShaderStage::Fragment ? SDL_SHADERCROSS_SHADERSTAGE_FRAGMENT
                                                              : SDL_SHADERCROSS_SHADERSTAGE_COMPUTE;
    SDL_ShaderCross_SPIRV_Info info{reinterpret_cast<const Uint8*>(result.spirv.data()), result.spirv.size() * 4, "main", stage, 0};
    auto* text = target == ShaderTarget::Metal ? SDL_ShaderCross_TranspileMSLFromSPIRV(&info) : SDL_ShaderCross_TranspileHLSLFromSPIRV(&info);
    if (!text) {
      result.error = SDL_GetError();
      if (result.error.empty()) {
        result.error = "ShaderCross translation failed";
      }

      return result;
    }

    std::unique_ptr<void, decltype(&SDL_free)> owner(text, SDL_free);
    result.source = static_cast<const char*>(text);
    if (target == ShaderTarget::DirectX) {
      // D3D shader model 5.0 uses one register space.
      for (auto pos = result.source.find(", space0"); pos != std::string::npos; pos = result.source.find(", space0")) {
        result.source.erase(pos, 8);
      }
    }
  }

  return result;
}

ShaderBinary failure(std::string error) {
  ShaderBinary result;
  result.error = std::move(error);
  return result;
}
} // namespace

CompiledShader compileShader(ShaderStageKind stage, ShaderTarget target) {
  const std::string path = stage == ShaderStage::Vertex ? "assets/shaders/ui.vert" : "assets/shaders/ui.frag";
  auto source = readSource(path);
  if (source.empty()) {
    CompiledShader result;
    result.error = "Missing shader " + path;
    return result;
  }

  return translate({stage, std::move(source)}, target);
}

ShaderBinary compileShader(const ShaderSource& shader, BackendType backend) {
  if (shader.language == ShaderLanguage::MSL && backend != BackendType::Metal) {
    return failure("MSL requires the Metal renderer");
  }

  if (shader.code.empty() || shader.code.contains(char(0)) || shader.entryPoint.empty() || shader.entryPoint.contains(char(0))) {
    return failure("Invalid shader source or entry point");
  }

  ShaderTarget target;
  switch (backend) {
  case BackendType::OpenGL:
    target = ShaderTarget::OpenGL;
    break;
  case BackendType::Vulkan:
    target = ShaderTarget::Vulkan;
    break;
  case BackendType::Direct3D11:
  case BackendType::Direct3D12:
#ifdef _WIN32
    target = ShaderTarget::DirectX;
    break;
#else
    return failure("Native DXBC compilation requires Windows");
#endif
  case BackendType::Metal:
#ifdef __APPLE__
    if (shader.language == ShaderLanguage::MSL) {
      return compileMetal(shader);
    }

    target = ShaderTarget::Metal;
    break;
#else
    return failure("Metal compilation requires an Apple device");
#endif
  default:
    return failure("Renderer has no native shader compiler");
  }

  auto translated = translate(shader, target);
  if (!translated.error.empty()) {
    return failure(std::move(translated.error));
  }
#ifdef __APPLE__
  if (target == ShaderTarget::Metal) {
    return compileMetal({shader.stage, std::move(translated.source), "main0", ShaderLanguage::MSL});
  }
#endif
  ShaderBinary result;
#ifdef _WIN32
  if (target == ShaderTarget::DirectX) {
    const auto profile = shader.stage == ShaderStage::Vertex ? "vs_5_0" : shader.stage == ShaderStage::Fragment ? "ps_5_0" : "cs_5_0";
    ShaderCache cache(profile, translated.source);
    result.bytecode = cache.load();
    result.cached = !result.bytecode.empty();
    if (!result.cached) {
      Microsoft::WRL::ComPtr<ID3DBlob> blob, errors;
      if (FAILED(D3DCompile(translated.source.data(), translated.source.size(), nullptr, nullptr, nullptr, "main", profile, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &blob, &errors))) {
        return failure(errors ? static_cast<const char*>(errors->GetBufferPointer()) : "DXBC compilation failed");
      }

      const auto* data = static_cast<const uint8_t*>(blob->GetBufferPointer());
      result.bytecode.assign(data, data + blob->GetBufferSize());
      cache.store(result.bytecode);
    }

    result.format = ShaderFormat::DXBC;
    return result;
  }
#endif
  result.format = target == ShaderTarget::OpenGL ? ShaderFormat::OpenGLSpirv : ShaderFormat::VulkanSpirv;
  result.spirv = std::move(translated.spirv);
  result.cached = translated.cached;
  return result;
}
} // namespace glacier::render
