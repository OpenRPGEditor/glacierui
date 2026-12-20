#pragma once
#include "glacier/render/RenderDevice.hpp"
#include "glacier/render/ShaderCompiler.hpp"
#include <cstring>

namespace glacier::render {
class StagedBuffer final : public GpuBuffer {
public:
  static std::unique_ptr<GpuBuffer> create(std::uint64_t handle, const BufferDesc& desc, RenderStats& stats, DiagnosticBag& diagnostics) {
    if (desc.byteSize > std::vector<std::byte>{}.max_size()) {
      diagnostics.error("Buffer size exceeds addressable storage");
      return {};
    }

    return std::make_unique<StagedBuffer>(handle, desc, stats);
  }

  StagedBuffer(std::uint64_t handle, const BufferDesc& desc, RenderStats& stats)
  : m_handle(handle)
  , m_type(desc.type)
  , m_usage(desc.usage)
  , m_name(desc.debugName)
  , m_storage(desc.byteSize)
  , m_stats(stats) {}

  std::uint64_t handle() const noexcept override {
    return m_handle;
  }

  BufferType type() const noexcept override {
    return m_type;
  }

  BufferUsage usage() const noexcept override {
    return m_usage;
  }

  std::size_t byteSize() const noexcept override {
    return m_storage.size();
  }

  std::string_view debugName() const noexcept override {
    return m_name;
  }

  void upload(std::span<const std::byte> data, std::size_t offsetBytes) override {
    if (offsetBytes > m_storage.max_size() || data.size() > m_storage.max_size() - offsetBytes) {
      m_diagnostics.error("Buffer upload exceeds addressable storage");
      return;
    }

    m_used = offsetBytes ? util::max(m_used, offsetBytes + data.size()) : data.size();
    if (offsetBytes + data.size() > m_storage.size()) {
      m_storage.resize(offsetBytes + data.size());
    }

    if (!data.empty()) {
      std::memcpy(m_storage.data() + offsetBytes, data.data(), data.size());
      ++m_stats.bufferUploads;
      m_stats.uploadedBytes += data.size();
    }
  }

  std::span<const std::byte> data() const {
    return {m_storage.data(), m_used};
  }

  void resize(std::size_t newByteSize) override {
    if (newByteSize > m_storage.max_size()) {
      m_diagnostics.error("Buffer size exceeds addressable storage");
      return;
    }

    m_storage.resize(newByteSize);
    m_used = util::min(m_used, newByteSize);
  }

private:
  std::uint64_t m_handle;
  std::size_t m_used = 0;
  BufferType m_type;
  BufferUsage m_usage;
  std::string m_name;
  std::vector<std::byte> m_storage;
  RenderStats& m_stats;
};

class StagedShaderProgram final : public ShaderProgram {
public:
  StagedShaderProgram(std::uint64_t handle, const ShaderProgramDesc& desc, BackendType backend = BackendType::Null)
  : m_handle(handle)
  , m_name(desc.debugName) {
    if (desc.builtInUI && desc.stages.empty()) {
      m_linked = true;
      return;
    }

    if (desc.stages.empty()) {
      m_lastError = "Shader program requires a stage";
      return;
    }

    for (const auto& input : desc.stages) {
      if (binary(input.stage)) {
        m_lastError = "Duplicate shader stage";
        return;
      }

      auto stage = compileShader(input, backend);
      if (!stage) {
        m_lastError = std::move(stage.error);
        return;
      }

      m_stages.emplace_back(input.stage, std::move(stage));
    }

    m_linked = true;
  }

  const ShaderBinary* binary(ShaderStage stage) const noexcept override {
    for (const auto& [kind, compiled] : m_stages) {
      if (kind == stage) {
        return &compiled;
      }
    }

    return nullptr;
  }

  std::uint64_t handle() const noexcept override {
    return m_handle;
  }

  bool isLinked() const noexcept override {
    return m_linked;
  }

  std::string_view debugName() const noexcept override {
    return m_name;
  }

  std::string_view lastError() const noexcept override {
    return m_lastError;
  }

  void bind() override {}

  void setUniformInt(std::string_view, int) override {}

  void setUniformFloat(std::string_view, float) override {}

  void setUniformVec2(std::string_view, const Vec2&) override {}

  void setUniformColor(std::string_view, const Color&) override {}

  void setUniformMat4(std::string_view, std::span<const float, 16>) override {}

private:
  std::uint64_t m_handle;
  std::string m_name;
  std::string m_lastError;
  std::vector<std::pair<ShaderStage, ShaderBinary>> m_stages;
  bool m_linked = false;
};

class StagedTexture2D final : public Texture2D {
public:
  StagedTexture2D(std::uint64_t handle, const TextureDesc& desc)
  : filter(desc.filter)
  , m_handle(handle)
  , m_width(desc.width)
  , m_height(desc.height)
  , m_name(desc.debugName) {}

  std::uint64_t handle() const noexcept override {
    return m_handle;
  }

  std::uint32_t width() const noexcept override {
    return m_width;
  }

  std::uint32_t height() const noexcept override {
    return m_height;
  }

  std::string_view debugName() const noexcept override {
    return m_name;
  }

  uint64_t revision{};
  TextureFilter filter;
  std::vector<std::byte> pixels;

  void uploadRGBA8(std::span<const std::byte> bytes, std::uint32_t width, std::uint32_t height) override {
    if (!width || !height || width > pixels.max_size() / 4 / height || bytes.size() != size_t(width) * height * 4) {
      m_diagnostics.error("Invalid texture size {}x{} for {} bytes", width, height, bytes.size());
      return;
    }

    pixels.assign(bytes.begin(), bytes.end());
    ++revision;
    m_width = width;
    m_height = height;
  }

private:
  std::uint64_t m_handle;
  std::uint32_t m_width;
  std::uint32_t m_height;
  std::string m_name;
};

class StagedPipeline final : public RenderPipeline {
public:
  StagedPipeline(std::uint64_t handle, const PipelineDesc& desc)
  : m_handle(handle)
  , m_name(desc.debugName)
  , m_shader(desc.shaderProgram)
  , m_blendMode(desc.blendMode) {}

  std::uint64_t handle() const noexcept override {
    return m_handle;
  }

  std::string_view debugName() const noexcept override {
    return m_name;
  }

  ShaderProgram* shaderProgram() const noexcept override {
    return m_shader;
  }

  BlendMode blendMode() const noexcept override {
    return m_blendMode;
  }

  void bind() override {
    if (m_shader) {
      m_shader->bind();
    }
  }

private:
  std::uint64_t m_handle;
  std::string m_name;
  ShaderProgram* m_shader;
  BlendMode m_blendMode;
};

} // namespace glacier::render
