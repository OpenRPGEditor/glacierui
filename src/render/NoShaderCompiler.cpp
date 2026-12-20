#include "glacier/render/ShaderCompiler.hpp"

namespace glacier::render {
ShaderBinary compileShader(const ShaderSource&, BackendType) {
  ShaderBinary result;
  result.error = "This build has no native shader compiler";
  return result;
}
} // namespace glacier::render
