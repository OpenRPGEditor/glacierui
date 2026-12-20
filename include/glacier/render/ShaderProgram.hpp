#pragma once

#include "glacier/core/Types.hpp"
#include "glacier/render/RenderTypes.hpp"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace glacier::render {

enum class ShaderLanguage {
  GLSL,
  HLSL,
  MSL
};

struct ShaderSource {
  ShaderStage stage = ShaderStage::Vertex;
  std::string code;
  std::string entryPoint = "main";
  ShaderLanguage language = ShaderLanguage::GLSL;
};

struct ShaderProgramDesc {
  std::string debugName;
  std::vector<ShaderSource> stages;
  bool builtInUI = false;
};

// Separate GPU primitive representing a compiled and linked shader program.
struct ShaderBinary;

class ShaderProgram {
public:
  virtual ~ShaderProgram() = default;

  [[nodiscard]] virtual std::uint64_t handle() const noexcept = 0;
  [[nodiscard]] virtual bool isLinked() const noexcept = 0;
  [[nodiscard]] virtual std::string_view debugName() const noexcept = 0;
  [[nodiscard]] virtual std::string_view lastError() const noexcept = 0;

  [[nodiscard]] virtual const ShaderBinary* binary(ShaderStage) const noexcept {
    return nullptr;
  }

  virtual void bind() = 0;
  virtual void setUniformInt(std::string_view name, int value) = 0;
  virtual void setUniformFloat(std::string_view name, float value) = 0;
  virtual void setUniformVec2(std::string_view name, const Vec2& value) = 0;
  virtual void setUniformColor(std::string_view name, const Color& value) = 0;
  virtual void setUniformMat4(std::string_view name, std::span<const float, 16> matrix) = 0;
};

} // namespace glacier::render
