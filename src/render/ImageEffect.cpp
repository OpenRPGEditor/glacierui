#include "glacier/render/ImageEffect.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/render/ShaderCompiler.hpp"
#include "glacier/util/Math.hpp"
#include "ShaderCompiler.hpp"
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include <algorithm>
#include <array>

namespace glacier::render {
namespace {

constexpr std::string_view gkWhitespace = " \t\r\n";
constexpr std::string_view gkLetters = "_abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";
constexpr std::string_view gkDigits = "0123456789";

std::string_view nextToken(std::string_view& text) {
  while (!text.empty()) {
    if (gkWhitespace.contains(text.front())) {
      text.remove_prefix(1);
    } else if (text.starts_with("//")) {
      const auto end = text.find_first_of("\r\n");
      text.remove_prefix(util::min(end, text.size()));
    } else {
      break;
    }
  }

  if (text.empty()) {
    return {};
  }

  std::size_t length = 1;
  if (gkLetters.contains(text.front())) {
    while (length < text.size() && (gkLetters.contains(text.at(length)) || gkDigits.contains(text.at(length)))) {
      ++length;
    }
  } else if (gkDigits.contains(text.front()) || (text.starts_with('.') && text.size() > 1 && gkDigits.contains(text.at(1)))) {
    while (length < text.size() && (gkDigits.contains(text.at(length)) || text.at(length) == '.')) {
      ++length;
    }

    if (length < text.size() && (text.at(length) == 'e' || text.at(length) == 'E')) {
      ++length;
      if (length < text.size() && (text.at(length) == '-' || text.at(length) == '+')) {
        ++length;
      }

      while (length < text.size() && gkDigits.contains(text.at(length))) {
        ++length;
      }
    }
  }

  const auto token = text.substr(0, length);
  text.remove_prefix(length);
  return token;
}

// This is an allowlist for a single return expression. glslang still checks
// the complete GLSL stage for syntactic and type correctness before use.
bool permitted(std::string_view text, int& count) {
  constexpr std::array signature{"vec4", "effect", "(", "vec4", "color", ",", "vec2", "uv", ")", "{", "return"};
  constexpr std::array names{
      "params",        "color",    "uv",        "float",   "vec2",  "vec3",    "vec4",    "sampleAt",   "samplePremultiplied",
      "unpremultiply", "abs",      "min",       "max",     "clamp", "mix",     "step",    "smoothstep", "dot",
      "length",        "distance", "normalize", "reflect", "fract", "floor",   "ceil",    "round",      "mod",
      "pow",           "exp",      "sqrt",      "sin",     "cos",   "radians", "degrees",
  };
  constexpr std::string_view operators = "+-*/,.<>?:!";
  if (text.empty() || text.size() > ImageEffect::skMaxSourceBytes || text.contains('\0') || text.contains('\\') || text.contains('#') || text.contains("/*") || text.contains("++") ||
      text.contains("--")) {
    return false;
  }

  for (const auto* word : signature) {
    if (nextToken(text) != word) {
      return false;
    }
  }

  int depth = 0;
  int samples = 0;
  bool swizzle = false;
  for (count = 0; count <= ImageEffect::skMaxTokens; ++count) {
    const auto token = nextToken(text);
    if (token.empty()) {
      return false;
    }

    if (token == ";") {
      return count > 0 && depth == 0 && nextToken(text) == "}" && nextToken(text).empty();
    }

    if (swizzle) {
      if (token.size() > 4 || token.find_first_not_of("xyzwrgba") != std::string_view::npos) {
        return false;
      }
    } else if (token == "(") {
      if (++depth > ImageEffect::skMaxDepth) {
        return false;
      }
    } else if (token == ")") {
      if (--depth < 0) {
        return false;
      }
    } else if (token == "sampleAt" || token == "samplePremultiplied") {
      if (++samples > ImageEffect::skMaxSamples) {
        return false;
      }
    } else if (!gkDigits.contains(token.front()) && !token.starts_with('.') &&
               !std::ranges::any_of(names,
                                    [token](std::string_view name) {
                                      return name == token;
                                    }) &&
               (token.size() != 1 || !operators.contains(token.front()))) {
      return false;
    }

    swizzle = token == ".";
  }

  return false;
}
} // namespace

std::shared_ptr<const ImageEffect> ImageEffect::compile(BackendType backend, std::string_view source, std::string& error) {
  error.clear();
  if (backend != BackendType::OpenGL && backend != BackendType::Vulkan && backend != BackendType::Direct3D11 && backend != BackendType::Direct3D12) {
    error = "The selected renderer does not support image effects";
    return {};
  }

  int tokens{};
  if (!permitted(source, tokens)) {
    error = "Expected one bounded GLSL effect function returning a color expression";
    return {};
  }

  auto fragment = uiShaderSource(ShaderStage::Fragment);
  constexpr std::string_view begin = "// glacier:effect";
  constexpr std::string_view end = "// glacier:end";
  const auto first = fragment.code.find(begin);
  const auto last = fragment.code.find(end);
  if (first == std::string::npos || last == std::string::npos || first >= last) {
    error = "Image effect template is unavailable";
    return {};
  }

  fragment.code.replace(first, last + end.size() - first, source);
  auto binary = compileShader(fragment, backend);
  if (!binary) {
    error = std::move(binary.error);
    return {};
  }

  return std::shared_ptr<const ImageEffect>(new ImageEffect(backend, std::move(binary), std::move(fragment.code), tokens));
}
} // namespace glacier::render
