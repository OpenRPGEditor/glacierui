#include "glacier/render/ImageEffect.hpp"
#include "glacier/render/ShaderCompiler.hpp"

#include <memory>
#include <string_view>

namespace glacier::render {
ShaderBinary compileShader(const ShaderSource&, BackendType) {
  ShaderBinary result;
  result.error = "This build has no native shader compiler";
  return result;
}

std::shared_ptr<const ImageEffect> ImageEffect::compile(BackendType /*backend*/, std::string_view /*source*/, std::string& error) {
  error = "This build has no native shader compiler";
  return {};
}
} // namespace glacier::render
