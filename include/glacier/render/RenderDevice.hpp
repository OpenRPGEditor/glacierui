#pragma once
#include "glacier/render/RenderStatus.hpp"

#include "glacier/render/GpuBuffer.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/RenderPipeline.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/render/ShaderProgram.hpp"
#include "glacier/render/Texture.hpp"

#include <memory>
#include <string>
#include <string_view>

namespace glacier::render {

// Abstract multi-backend GPU device factory. Each GPU primitive is created and
// managed independently (buffers, shader programs, textures, pipelines, windows).
class RenderDevice : public RenderStatus {
public:
  virtual ~RenderDevice() = default;

  [[nodiscard]] virtual BackendType backendType() const noexcept = 0;
  [[nodiscard]] virtual std::string_view backendName() const noexcept = 0;

  [[nodiscard]] virtual std::string_view deviceName() const noexcept {
    return m_deviceName.empty() ? backendName() : std::string_view(m_deviceName);
  }

  virtual void setDeviceName(std::string name) {
    m_deviceName = std::move(name);
  }

  [[nodiscard]] virtual std::unique_ptr<RenderWindow> createWindow(const RenderWindowDesc& desc) = 0;
  [[nodiscard]] virtual std::unique_ptr<GpuBuffer> createBuffer(const BufferDesc& desc) = 0;
  [[nodiscard]] virtual std::unique_ptr<ShaderProgram> createShaderProgram(const ShaderProgramDesc& desc) = 0;
  [[nodiscard]] virtual std::unique_ptr<Texture2D> createTexture(const TextureDesc& desc) = 0;
  [[nodiscard]] virtual std::unique_ptr<RenderPipeline> createPipeline(const PipelineDesc& desc) = 0;

  virtual void drawIndexed(RenderPipeline& pipeline, GpuBuffer& vertexBuffer, GpuBuffer& indexBuffer, Texture2D* texture, const DrawCommand& command) = 0;

  [[nodiscard]] virtual const RenderStats& stats() const noexcept = 0;
  virtual void resetStats() noexcept = 0;

protected:
  std::string m_deviceName{};
};

} // namespace glacier::render
