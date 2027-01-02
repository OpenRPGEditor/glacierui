#include "ShaderCompiler.hpp"
#include "glacier/core/Resource.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/render/ShaderProgram.hpp"
#include "ShaderCache.hpp"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <glslang/build_info.h>
#include <glslang/Public/ResourceLimits.h>
#include <glslang/Public/ShaderLang.h>
#include <ios>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_stdinc.h>
#include <span>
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
namespace fs = std::filesystem;

struct Glslang {
  Glslang() = default;
  Glslang(const Glslang&) = delete;
  Glslang(Glslang&&) = delete;
  Glslang& operator=(const Glslang&) = delete;
  Glslang& operator=(Glslang&&) = delete;

  bool ready = glslang::InitializeProcess();

  ~Glslang() {
    if (ready) {
      glslang::FinalizeProcess();
    }
  }
};

struct ShaderCross {
  ShaderCross() = default;
  ShaderCross(const ShaderCross&) = delete;
  ShaderCross(ShaderCross&&) = delete;
  ShaderCross& operator=(const ShaderCross&) = delete;
  ShaderCross& operator=(ShaderCross&&) = delete;

  bool ready = SDL_ShaderCross_Init();

  ~ShaderCross() {
    if (ready) {
      SDL_ShaderCross_Quit();
    }
  }
};

// ShaderCross and the disk cache both consume the native byte representation.
template <class Buffer>
std::span<const uint8_t> shaderBytes(const Buffer& buffer) {
  const void* data = buffer.data();
  return {static_cast<const uint8_t*>(data), std::span(buffer).size_bytes()};
}

std::string readSource(const std::string& path) {
  if (const auto bytes = Resource::read(":/" + path)) {
    return {bytes->begin(), bytes->end()};
  }

  std::ifstream file(fs::path(GLACIER_SHADER_ROOT) / path, std::ios::binary);
  if (!file) {
    return {};
  }

  return {std::istreambuf_iterator<char>(file), {}};
}

bool compileModule(CompiledShader& result, const ShaderSource& input, bool gl, bool metal = false) {
  const bool hlsl = input.language == ShaderLanguage::HLSL;
  auto stage = EShLangCompute;
  if (input.stage == ShaderStage::Vertex) {
    stage = EShLangVertex;
  } else if (input.stage == ShaderStage::Fragment) {
    stage = EShLangFragment;
  }

  const auto identity = std::format("v2/{}/{}/{}/{}/{}/{}/{}/{}", GLSLANG_VERSION_MAJOR, GLSLANG_VERSION_MINOR, GLSLANG_VERSION_PATCH, static_cast<int>(stage), static_cast<int>(input.language),
                                    input.entryPoint.size(), input.entryPoint, input.code);
  const auto* const desktopTarget = gl ? "spirv-gl" : "spirv-vk";
  const auto* const cacheTarget = metal ? "spirv-metal" : desktopTarget;
  const ShaderCache cache(cacheTarget, identity);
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
  static const Glslang skRuntime;
  if (!skRuntime.ready) {
    result.error = "Cannot initialize glslang";
    return false;
  }

  glslang::TShader shader(stage);
  const char* source = input.code.c_str();
  shader.setStrings(&source, 1);
  if (metal && !hlsl) {
    shader.setPreamble("#define GLACIER_METAL 1\n");
  }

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

  cache.store(shaderBytes(result.spirv));
  return true;
}

// Translate Vulkan-style HLSL resources to the combined samplers expected by desktop GL.
bool desktopSource(CompiledShader& result) {
  spvc_context context{};
  if (spvc_context_create(&context) != SPVC_SUCCESS) {
    result.error = "Cannot start SPIRV-Cross";
    return false;
  }

  const std::unique_ptr<spvc_context_s, decltype(&spvc_context_destroy)> owner(context, spvc_context_destroy);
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

bool nativeSource(CompiledShader& result, ShaderStage stage, ShaderTarget target) {
  static const ShaderCross skRuntime;
  if (!skRuntime.ready) {
    result.error = "Cannot initialize SDL_shadercross";
    return false;
  }

  auto kind = SDL_SHADERCROSS_SHADERSTAGE_COMPUTE;
  if (stage == ShaderStage::Vertex) {
    kind = SDL_SHADERCROSS_SHADERSTAGE_VERTEX;
  } else if (stage == ShaderStage::Fragment) {
    kind = SDL_SHADERCROSS_SHADERSTAGE_FRAGMENT;
  }

  const auto bytes = shaderBytes(result.spirv);
  const SDL_ShaderCross_SPIRV_Info info{
      .bytecode = bytes.data(),
      .bytecode_size = bytes.size(),
      .entrypoint = "main",
      .shader_stage = kind,
      .props = 0,
  };
  auto* text = target == ShaderTarget::Metal ? SDL_ShaderCross_TranspileMSLFromSPIRV(&info) : SDL_ShaderCross_TranspileHLSLFromSPIRV(&info);
  if (text == nullptr) {
    result.error = SDL_GetError();
    if (result.error.empty()) {
      result.error = "ShaderCross translation failed";
    }

    return false;
  }

  const std::unique_ptr<void, decltype(&SDL_free)> owner(text, SDL_free);
  result.source = static_cast<const char*>(text);
  if (target == ShaderTarget::DirectX) {
    // D3D shader model 5.0 uses one register space.
    for (auto pos = result.source.find(", space0"); pos != std::string::npos; pos = result.source.find(", space0", pos)) {
      result.source.erase(pos, 8);
    }
  }

  return true;
}

bool translateSource(CompiledShader& result, ShaderStage stage, ShaderTarget target) {
  const auto* const nativeBackend = target == ShaderTarget::DirectX ? "hlsl" : "msl";
  const auto* const backend = target == ShaderTarget::OpenGL ? "glsl" : nativeBackend;
  const auto identity = std::format("v1/{}/{}.{}.{}/{}.{}.{}/{}", static_cast<int>(stage), SDL_SHADERCROSS_MAJOR_VERSION, SDL_SHADERCROSS_MINOR_VERSION, SDL_SHADERCROSS_MICRO_VERSION,
                                    SPVC_C_API_VERSION_MAJOR, SPVC_C_API_VERSION_MINOR, SPVC_C_API_VERSION_PATCH, spvc_get_commit_revision_and_timestamp());
  const ShaderCache cache(backend, identity, result.spirv);
  const auto bytes = cache.load();
  if (!bytes.empty() && !std::ranges::contains(bytes, 0)) {
    result.source.assign(bytes.begin(), bytes.end());
    return true;
  }

  result.cached = false;
  if (!(target == ShaderTarget::OpenGL ? desktopSource(result) : nativeSource(result, stage, target))) {
    return false;
  }

  cache.store(shaderBytes(result.source));
  return true;
}

CompiledShader translate(const ShaderSource& input, ShaderTarget target) {
  static std::mutex lock;
  std::lock_guard guard(lock);
  CompiledShader result;
  if (input.code.empty() || input.code.contains('\0') || input.entryPoint.empty() || input.entryPoint.contains('\0')) {
    result.error = "Invalid shader source or entry point";
    return result;
  }

  const bool gl = target == ShaderTarget::OpenGL;
  const bool hlsl = input.language == ShaderLanguage::HLSL;
  result.source = input.code;
  if (!compileModule(result, input, gl && !hlsl, target == ShaderTarget::Metal)) {
    return result;
  }

  if (gl && hlsl) {
    if (translateSource(result, input.stage, target)) {
      const bool cached = result.cached;
      compileModule(result, {.stage = input.stage, .code = result.source}, true);
      result.cached &= cached;
    }
  } else if (target == ShaderTarget::Metal || target == ShaderTarget::DirectX) {
    translateSource(result, input.stage, target);
  }

  return result;
}

ShaderBinary failure(std::string error) {
  ShaderBinary result;
  result.error = std::move(error);
  return result;
}
} // namespace

ShaderSource uiShaderSource(ShaderStage stage) {
  if (stage == ShaderStage::Vertex) {
    return {.stage = stage, .code = readSource("assets/shaders/ui.vert")};
  }

  if (stage == ShaderStage::Fragment) {
    return {.stage = stage, .code = readSource("assets/shaders/ui.frag")};
  }

  return {.stage = stage, .code = {}};
}

CompiledShader compileShader(ShaderStageKind stage, ShaderTarget target) {
  const auto source = uiShaderSource(stage);
  if (source.code.empty()) {
    CompiledShader result;
    result.error = stage == ShaderStage::Vertex ? "Missing UI vertex shader" : "Missing UI fragment shader";
    return result;
  }

  return translate(source, target);
}

ShaderBinary compileShader(const ShaderSource& shader, BackendType backend) {
  if (shader.language == ShaderLanguage::MSL && backend != BackendType::Metal) {
    return failure("MSL requires the Metal renderer");
  }

  if (shader.code.empty() || shader.code.contains('\0') || shader.entryPoint.empty() || shader.entryPoint.contains('\0')) {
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
    const ShaderCache cache(profile, std::format("dxbc/v1/{}/{}", D3DCOMPILE_OPTIMIZATION_LEVEL3, translated.source));
    result.bytecode = cache.load();
    result.cached = result.bytecode.size() >= 32 && std::memcmp(result.bytecode.data(), "DXBC", 4) == 0;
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
