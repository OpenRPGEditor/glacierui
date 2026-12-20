#include "glacier/render/backends/null/NullBackend.hpp"
#include "Staging.hpp"

#include "../../platform/null/NullRenderWindow.hpp"

namespace glacier::render {
std::unique_ptr<RenderWindow> NullRenderDevice::createWindow(const RenderWindowDesc& desc) {
  return std::make_unique<NullRenderWindow>(desc);
}

std::unique_ptr<GpuBuffer> NullRenderDevice::createBuffer(const BufferDesc& desc) {
  return StagedBuffer::create(m_nextHandle++, desc, m_stats, m_diagnostics);
}

std::unique_ptr<ShaderProgram> NullRenderDevice::createShaderProgram(const ShaderProgramDesc& desc) {
  return std::make_unique<StagedShaderProgram>(m_nextHandle++, desc);
}

std::unique_ptr<Texture2D> NullRenderDevice::createTexture(const TextureDesc& desc) {
  return std::make_unique<StagedTexture2D>(m_nextHandle++, desc);
}

std::unique_ptr<RenderPipeline> NullRenderDevice::createPipeline(const PipelineDesc& desc) {
  return std::make_unique<StagedPipeline>(m_nextHandle++, desc);
}

void NullRenderDevice::drawIndexed(RenderPipeline& pipeline, GpuBuffer&, GpuBuffer&, Texture2D*, const DrawCommand& command) {
  pipeline.bind();
  ++m_stats.drawCalls;
  m_stats.indexCount += command.indexCount;
}

} // namespace glacier::render
