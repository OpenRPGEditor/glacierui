#pragma once

#include "glacier/render/RenderTypes.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace glacier::render {

class ShaderProgram;

struct PipelineDesc {
  std::string debugName;
  ShaderProgram* shaderProgram = nullptr;
  BlendMode blendMode = BlendMode::AlphaBlend;
  bool scissorTest = true;
  bool depthTest = false;
  bool cullBackFaces = false;
};

// Separate GPU primitive encapsulating pipeline state & bound shader program.
class RenderPipeline {
public:
  virtual ~RenderPipeline() = default;

  [[nodiscard]] virtual std::uint64_t handle() const noexcept = 0;
  [[nodiscard]] virtual std::string_view debugName() const noexcept = 0;
  [[nodiscard]] virtual ShaderProgram* shaderProgram() const noexcept = 0;
  [[nodiscard]] virtual BlendMode blendMode() const noexcept = 0;

  virtual void bind() = 0;
};

} // namespace glacier::render
