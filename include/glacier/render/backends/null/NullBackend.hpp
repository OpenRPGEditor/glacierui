#pragma once

#include "glacier/render/RenderDevice.hpp"

namespace glacier::render {

// Reference headless backend implementing every GPU primitive interface.
// Used for automated testing, CI verification, and as a blueprint for OpenGL,
// Vulkan, Direct3D 12, and Metal backends.
class NullRenderDevice final : public RenderDevice {
public:
  NullRenderDevice() = default;
  ~NullRenderDevice() override = default;

  [[nodiscard]] BackendType backendType() const noexcept override {
    return BackendType::Null;
  }

  [[nodiscard]] std::string_view backendName() const noexcept override {
    return "Null";
  }

  [[nodiscard]] std::unique_ptr<RenderWindow> createWindow(const RenderWindowDesc& desc) override;
  [[nodiscard]] std::unique_ptr<GpuBuffer> createBuffer(const BufferDesc& desc) override;
  [[nodiscard]] std::unique_ptr<ShaderProgram> createShaderProgram(const ShaderProgramDesc& desc) override;
  [[nodiscard]] std::unique_ptr<Texture2D> createTexture(const TextureDesc& desc) override;
  [[nodiscard]] std::unique_ptr<RenderPipeline> createPipeline(const PipelineDesc& desc) override;

  void drawIndexed(RenderPipeline& pipeline, GpuBuffer& vertexBuffer, GpuBuffer& indexBuffer, Texture2D* texture, const DrawCommand& command) override;

  [[nodiscard]] const RenderStats& stats() const noexcept override {
    return m_stats;
  }

  void resetStats() noexcept override {
    m_stats = {};
  }

private:
  std::uint64_t m_nextHandle = 1;
  RenderStats m_stats{};
};

} // namespace glacier::render
