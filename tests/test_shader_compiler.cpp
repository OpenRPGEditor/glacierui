#include "glacier/core/Image.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/ImageEffect.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/render/ShaderCompiler.hpp"
#include "glacier/render/ShaderProgram.hpp"
#ifndef GLACIER_TEST_SHADER_ROOT
#include "glacier/core/Resource.hpp"
#endif
#include "ShaderCache.hpp"
#include "ShaderCompiler.hpp"
#include "ShaderFixtures.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <ratio>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace {
namespace render = glacier::render;
using render::BackendType;
using render::compileShader;
using render::ShaderLanguage;
using render::ShaderSource;
using render::ShaderStage;
using render::ShaderTarget;

bool measureEffects() {
  using Clock = std::chrono::steady_clock;
  using Effect = render::ImageEffect;
  constexpr int referenceTokens = 192;
  constexpr int repeats = 32;
  const auto shader = glacier::test::shaderSource("swap.glsl");
  const auto first = shader.find("sampleAt");
  const auto end = shader.find(';', first);
  if (first == std::string::npos || end == std::string::npos) {
    return false;
  }

  const auto stage = [&](const std::string& body) {
    auto source = shader;
    source.replace(first, end - first, body);
    return source;
  };
  std::string error;
  // Warm up glslang once so first-use initialization does not skew the reference.
  const auto startCompiler = Clock::now();
  if (!Effect::compile(BackendType::OpenGL, shader + "\n// init " + std::to_string(startCompiler.time_since_epoch().count()), error)) {
    return false;
  }

  std::cout << "Compiler setup and first effect " << std::chrono::duration<double, std::micro>(Clock::now() - startCompiler).count() << " us\n";
  for (const int tokens : {referenceTokens, referenceTokens * 4, Effect::skMaxTokens}) {
    // Four tokens for the constructor and four per weighted color term.
    std::string body = "vec4(color)";
    for (int index = 4; index < tokens; index += 4) {
      body += " + color * 0.001";
    }

    const auto source = stage(body) + "\n// " + std::to_string(Clock::now().time_since_epoch().count());
    const auto start = Clock::now();
    const auto effect = Effect::compile(BackendType::OpenGL, source, error);
    const auto cold = Clock::now();
    if (!effect || effect->binary().cached || effect->tokenCount() != tokens) {
      std::cerr << tokens << " tokens: " << error << '\n';
      return false;
    }

    for (int pass = 0; pass < repeats; ++pass) {
      const auto cached = Effect::compile(BackendType::OpenGL, source, error);
      if (!cached || !cached->binary().cached || cached->tokenCount() != tokens) {
        return false;
      }
    }

    using Micros = std::chrono::duration<double, std::micro>;
    const auto warm = Micros(Clock::now() - cold).count() / repeats;
    std::cout << tokens << " tokens, cold " << Micros(cold - start).count() << " us, cached " << warm << " us\n";
    if (tokens == Effect::skMaxTokens && Effect::compile(BackendType::OpenGL, stage(body + "+color"), error)) {
      return false;
    }
  }

  std::string samples = "sampleAt(uv)";
  for (int sample = 1; sample < Effect::skMaxSamples; ++sample) {
    samples += "+sampleAt(uv)";
  }

  const auto nested = [](int depth) {
    return std::string(depth, '(') + "color" + std::string(depth, ')');
  };
  return Effect::compile(BackendType::OpenGL, stage(samples), error) && !Effect::compile(BackendType::OpenGL, stage(samples + "+sampleAt(uv)"), error) &&
         Effect::compile(BackendType::OpenGL, stage(nested(Effect::skMaxDepth)), error) && !Effect::compile(BackendType::OpenGL, stage(nested(Effect::skMaxDepth + 1)), error);
}

bool checkDrawBatches(const glacier::Image& image, const glacier::Image& filtered, const glacier::Image& alternate) {
  render::Renderer renderer({.backend = BackendType::Null});
  if (!renderer.isValid()) {
    return false;
  }

  renderer.beginFrame(glacier::Theme::dark());
  const glacier::Rect clip{.x = 2, .y = 3, .width = 24, .height = 24};
  renderer.pushClipRect(clip);
  renderer.drawImage({.x = 2, .y = 3, .width = 8, .height = 8}, filtered);
  renderer.drawImage({.x = 10, .y = 3, .width = 8, .height = 8}, filtered);
  renderer.drawImage({.x = 18, .y = 3, .width = 8, .height = 8}, image.withEffect(filtered.effect()));
  renderer.drawImage({.x = 2, .y = 11, .width = 8, .height = 8}, alternate);
  renderer.drawImage({.x = 10, .y = 11, .width = 8, .height = 8}, image);
  renderer.drawImage({.x = 30, .y = 30, .width = 8, .height = 8}, filtered);
  renderer.popClipRect();
  renderer.endFrame(false);

  const auto& batches = renderer.drawList().commands;
  return batches.size() == 4 && batches.front().indexCount == 12 && batches.front().effect == filtered.effect() && batches.front().parameters == filtered.effectParameters() &&
         batches.at(1).effect == filtered.effect() && batches.at(1).parameters == render::EffectParameters{} && batches.at(2).effect == alternate.effect() && !batches.back().effect &&
         std::ranges::all_of(batches, [&](const auto& batch) {
           return batch.clipRect == clip && batch.textureHandle == batches.front().textureHandle;
         });
}

bool checkEffects(const std::vector<BackendType>& backends, bool unwritable) {
  const auto source = glacier::test::shaderSource("swap.glsl");
  std::string error;
  for (const auto backend : backends) {
    if (backend == BackendType::Metal) {
      continue;
    }

    const auto first = render::ImageEffect::compile(backend, source, error);
    const auto second = render::ImageEffect::compile(backend, source, error);
    if (!first || !second || !error.empty() || first->backend() != backend || !first->binary() || second->binary().cached == unwritable) {
      std::cerr << error << '\n';
      return false;
    }

    const auto alpha = glacier::test::shaderSource("premultiplied.glsl");
    if (!render::ImageEffect::compile(backend, alpha, error)) {
      std::cerr << error << '\n';
      return false;
    }

    const std::array<uint8_t, 4> bytes{40, 60, 90, 255};
    const auto image = glacier::Image::fromRGBA8(1, 1, bytes);
    constexpr render::EffectParameters params{0.25F, 0.5F, 0.75F, 1.F};
    const auto filtered = image.withEffect(first, params);
    if (filtered.effectParameters() != params || filtered == image.withEffect(first) || filtered.withFilter(render::TextureFilter::Nearest).effectParameters() != params) {
      return false;
    }

    if (backend == BackendType::OpenGL && !checkDrawBatches(image, filtered, image.withEffect(second))) {
      return false;
    }

    if (image.effect() || filtered.effect() != first || filtered.rgba8().data() != image.rgba8().data() || filtered.withEffect({}) != image) {
      return false;
    }
  }

  for (const auto backend : {BackendType::Null, BackendType::Unavailable, BackendType::Metal, BackendType::Custom}) {
    if (render::ImageEffect::compile(backend, source, error) || error.empty()) {
      return false;
    }
  }

  const auto expression = source.find("sampleAt");
  const auto end = source.find(';', expression);
  if (expression == std::string::npos || end == std::string::npos) {
    return false;
  }

  for (const auto* invalid : {"#include", "while", "for", "do", "effect(color,uv)", "data[0]", "image.offset", "texture", "discard", "layout", "gl_FragCoord", "color; return color", "uv"}) {
    auto rejected = source;
    rejected.replace(expression, end - expression, invalid);
    if (render::ImageEffect::compile(BackendType::Vulkan, rejected, error) || error.empty()) {
      return false;
    }
  }

  for (const auto& rejected : {source + source, source + '\0', source + std::string(render::ImageEffect::skMaxSourceBytes, ' ')}) {
    if (render::ImageEffect::compile(BackendType::Vulkan, rejected, error) || error.empty()) {
      return false;
    }
  }

  return true;
}

bool checkCache(ShaderSource source, bool unwritable) {
  const auto run = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
  source.code += "\n// " + run;
  const auto first = compileShader(source, BackendType::Vulkan);
  const auto second = compileShader(source, BackendType::Vulkan);
  if (!first || !second || first.cached || second.cached == unwritable || second.spirv != first.spirv) {
    return false;
  }

  source.code.push_back('\n');
  const auto changed = compileShader(source, BackendType::Vulkan);
  if (!changed || changed.cached) {
    return false;
  }

  const auto gl = compileShader(source, BackendType::OpenGL);
  if (!gl || gl.cached) {
    return false;
  }

  const std::array<unsigned, 2> words{1, 2};
  const auto stages = std::span(words);
  const render::ShaderCache cache("test", run, stages.first(1), stages.last(1));
  const std::vector<uint8_t> bytes{1, 2, 3};
  cache.store(bytes);
  if (unwritable) {
    return cache.load().empty();
  }

  // The same bytes split differently across stages belong to another program.
  if (cache.load() != bytes || !render::ShaderCache("test", run, stages).load().empty()) {
    return false;
  }

  {
    std::ofstream damaged(cache.file(), std::ios::binary | std::ios::trunc);
    damaged << "broken-cache-entry";
  }

  if (!cache.load().empty()) {
    return false;
  }

  cache.store(bytes);
  std::error_code error;
  const bool recovered = cache.load() == bytes;
  std::filesystem::remove(cache.file(), error);
  return recovered;
}
} // namespace

int main(int argc, char** argv) {
  const std::span<char*> args(argv, static_cast<std::size_t>(argc));
  const auto option = args.size() > 1 ? std::string_view(args.subspan(1).front()) : std::string_view{};
  if (option == "--effect-benchmark") {
    return measureEffects() ? 0 : 1;
  }

  const bool unwritable = option == "--unwritable";
  const std::array<ShaderSource, 4> basic{
      {
          {.stage = ShaderStage::Vertex, .code = glacier::test::shaderSource("position.hlsl"), .entryPoint = "position", .language = ShaderLanguage::HLSL},
          {.stage = ShaderStage::Fragment, .code = glacier::test::shaderSource("sample.hlsl"), .entryPoint = "main", .language = ShaderLanguage::HLSL},
          {.stage = ShaderStage::Compute, .code = glacier::test::shaderSource("fill.hlsl"), .entryPoint = "main", .language = ShaderLanguage::HLSL},
          {.stage = ShaderStage::Fragment, .code = glacier::test::shaderSource("solid.frag")},
      },
  };

  if (!checkCache(basic.back(), unwritable)) {
    return 15;
  }

  const std::vector<BackendType> backends{
      BackendType::OpenGL,     BackendType::Vulkan,
#ifdef _WIN32
      BackendType::Direct3D11, BackendType::Direct3D12,
#endif
#ifdef __APPLE__
      BackendType::Metal,
#endif
  };

  if (!checkEffects(backends, unwritable)) {
    return 18;
  }

  for (const auto backend : backends) {
    for (const auto& source : basic) {
      const auto result = compileShader(source, backend);
      if (!result) {
        std::cerr << int(backend) << " " << int(source.stage) << " " << result.error << '\n';
        return 6;
      }

      const auto cached = compileShader(source, backend);
      if (!cached || cached.cached != (!unwritable || backend == BackendType::Metal) || cached.spirv != result.spirv || cached.bytecode != result.bytecode ||
          cached.metalFunction != result.metalFunction) {
        return 10;
      }

      if (backend == BackendType::Metal) {
        if (!result.metalFunction) {
          return 7;
        }
      } else if (backend == BackendType::Direct3D11 || backend == BackendType::Direct3D12) {
        if (result.bytecode.size() < 4 || std::string_view(reinterpret_cast<const char*>(result.bytecode.data()), 4) != "DXBC") {
          return 8;
        }
      } else if (result.spirv.empty() || result.spirv.front() != 0x07230203) {
        return 9;
      }
    }
  }

  const ShaderSource metal{.stage = ShaderStage::Fragment, .code = glacier::test::shaderSource("solid.metal"), .entryPoint = "color", .language = ShaderLanguage::MSL};
  for (const auto backend : {BackendType::OpenGL, BackendType::Vulkan, BackendType::Direct3D11, BackendType::Direct3D12, BackendType::Unavailable, BackendType::Null}) {
    const auto result = compileShader(metal, backend);
    if (result || !result.error.contains("MSL") || result.cached) {
      return 11;
    }
  }

#ifdef __APPLE__
  if (!compileShader(metal, BackendType::Metal) || !compileShader(metal, BackendType::Metal).cached) {
    return 12;
  }
#endif

  auto invalid = basic.front();
  invalid.entryPoint = "missing";
  if (compileShader(invalid, BackendType::Vulkan)) {
    return 13;
  }

  invalid.code = "invalid input";
  if (compileShader(invalid, BackendType::Vulkan)) {
    return 14;
  }

  for (const auto stage : {ShaderStage::Vertex, ShaderStage::Fragment}) {
    const auto ui = render::uiShaderSource(stage);
    if (ui.code.empty()) {
      return 16;
    }

#ifndef GLACIER_TEST_SHADER_ROOT
    const auto embedded = glacier::Resource::read(stage == ShaderStage::Vertex ? ":/assets/shaders/ui.vert" : ":/assets/shaders/ui.frag");
    if (!embedded || std::string(embedded->begin(), embedded->end()) != ui.code) {
      return 17;
    }
#endif

    for (const auto target : {ShaderTarget::OpenGL, ShaderTarget::Vulkan, ShaderTarget::Metal, ShaderTarget::DirectX}) {
      const auto shader = compileShader(stage, target);
      if (shader.spirv.empty() || shader.spirv.front() != 0x07230203 || shader.source.empty() || !shader.error.empty()) {
        return 1;
      }

      if (target == ShaderTarget::DirectX && !shader.source.contains("SV_")) {
        return 2;
      }

      if (target == ShaderTarget::Metal && !shader.source.contains("metal_stdlib")) {
        return 3;
      }

      if (target == ShaderTarget::Metal && stage == ShaderStage::Fragment) {
        // The texture constants and pixel buffer cannot share a Metal argument slot.
        for (const auto* slot : {"[[buffer(0)]]", "[[buffer(1)]]"}) {
          const auto first = shader.source.find(slot);
          if (first == std::string::npos || first != shader.source.rfind(slot)) {
            std::cerr << "Missing or duplicate Metal slot " << slot << '\n';
            return 19;
          }
        }
      }

      const auto cached = compileShader(stage, target);
      if (cached.cached == unwritable || cached.spirv != shader.spirv || cached.source != shader.source) {
        return 4;
      }
    }
  }

  return 0;
}
