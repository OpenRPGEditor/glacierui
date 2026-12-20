#pragma once

#include "glacier/render/RenderDevice.hpp"

namespace glacier::render {

// Default SDL3 GPU/Window backend implementing every GlacierUI GPU primitive
// independently (RenderWindow, GpuBuffer, ShaderProgram, Texture2D,
// RenderPipeline). No SDL3 headers are exposed in this header so any other
// backend (Vulkan, Direct3D 12, Metal, OpenGL, custom) can be dropped in via
// RenderDevice + BackendRegistry without changing application or widget code.
class SDL3RenderDevice final : public RenderDevice {
public:
  SDL3RenderDevice();
  ~SDL3RenderDevice() override;

  SDL3RenderDevice(const SDL3RenderDevice&) = delete;
  SDL3RenderDevice& operator=(const SDL3RenderDevice&) = delete;

  [[nodiscard]] BackendType backendType() const noexcept override {
    return BackendType::SDL3;
  }

  [[nodiscard]] std::string_view backendName() const noexcept override {
    return "SDL3";
  }

  [[nodiscard]] bool isNativeSDL3Active() const noexcept {
    return m_nativeActive;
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
  bool m_nativeActive = false;
  std::unique_ptr<RenderDevice> m_fallbackDevice;
  RenderStats m_stats{};

  struct Impl;
  std::unique_ptr<Impl> m_impl;
};

} // namespace glacier::render
