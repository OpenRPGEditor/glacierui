#pragma once

#include "glacier/core/Types.hpp"
#include "glacier/render/RenderTypes.hpp"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace glacier::render {

struct ShaderSource {
  ShaderStage stage = ShaderStage::Vertex;
  std::string code;
  std::string entryPoint = "main";
};

struct ShaderProgramDesc {
  std::string debugName;
  std::vector<ShaderSource> stages;
};

// Separate GPU primitive representing a compiled and linked shader program.
class ShaderProgram {
public:
  virtual ~ShaderProgram() = default;

  [[nodiscard]] virtual std::uint64_t handle() const noexcept = 0;
  [[nodiscard]] virtual bool isLinked() const noexcept = 0;
  [[nodiscard]] virtual std::string_view debugName() const noexcept = 0;
  [[nodiscard]] virtual std::string_view lastError() const noexcept = 0;

  virtual void bind() = 0;
  virtual void setUniformInt(std::string_view name, int value) = 0;
  virtual void setUniformFloat(std::string_view name, float value) = 0;
  virtual void setUniformVec2(std::string_view name, const Vec2& value) = 0;
  virtual void setUniformColor(std::string_view name, const Color& value) = 0;
  virtual void setUniformMat4(std::string_view name, std::span<const float, 16> matrix) = 0;
};

} // namespace glacier::render
