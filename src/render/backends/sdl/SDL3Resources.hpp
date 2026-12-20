#pragma once
#include "SDL3SharedState.hpp"
namespace glacier::render::sdl {
class SDL3Buffer final : public GpuBuffer {
public:
  SDL3Buffer(std::uint64_t handle, const BufferDesc& desc, RenderStats& stats)
  : m_handle(handle)
  , m_type(desc.type)
  , m_usage(desc.usage)
  , m_name(desc.debugName)
  , m_data(desc.byteSize)
  , m_stats(stats) {}

  std::uint64_t handle() const noexcept override { return m_handle; }

  BufferType type() const noexcept override { return m_type; }

  BufferUsage usage() const noexcept override { return m_usage; }

  std::size_t byteSize() const noexcept override { return m_data.size(); }

  std::string_view debugName() const noexcept override { return m_name; }

  const std::vector<std::byte>& cpuMirror() const noexcept { return m_data; }

  void upload(std::span<const std::byte> data, std::size_t offsetBytes) override {
    if (offsetBytes + data.size() > m_data.size()) {
      m_data.resize(offsetBytes + data.size());
    }
    if (!data.empty()) {
      std::memcpy(m_data.data() + offsetBytes, data.data(), data.size());
      ++m_stats.bufferUploads;
      m_stats.uploadedBytes += data.size();
    }
  }

  void resize(std::size_t newByteSize) override { m_data.resize(newByteSize); }

private:
  std::uint64_t m_handle;
  BufferType m_type;
  BufferUsage m_usage;
  std::string m_name;
  std::vector<std::byte> m_data;
  RenderStats& m_stats;
};

class SDL3ShaderProgram final : public ShaderProgram {
public:
  SDL3ShaderProgram(std::uint64_t handle, const ShaderProgramDesc& desc)
  : m_handle(handle)
  , m_name(desc.debugName)
  , m_linked(desc.builtInUI && desc.stages.empty()) {}

  std::uint64_t handle() const noexcept override { return m_handle; }

  bool isLinked() const noexcept override { return m_linked; }

  std::string_view debugName() const noexcept override { return m_name; }

  std::string_view lastError() const noexcept override { return m_linked ? "" : "SDL Renderer does not support custom shader stages"; }

  void bind() override {}

  void setUniformInt(std::string_view, int) override {}

  void setUniformFloat(std::string_view, float) override {}

  void setUniformVec2(std::string_view, const Vec2&) override {}

  void setUniformColor(std::string_view, const Color&) override {}

  void setUniformMat4(std::string_view, std::span<const float, 16>) override {}

private:
  std::uint64_t m_handle;
  std::string m_name;
  bool m_linked = true;
};

class SDL3Texture2D final : public Texture2D {
public:
  SDL3Texture2D(SDL3SharedState& state, std::uint64_t handle, const TextureDesc& desc)
  : m_state(state)
  , m_handle(handle)
  , m_width(desc.width)
  , m_height(desc.height)
  , m_name(desc.debugName)
  , m_filter(desc.filter) {
    m_state.textures.push_back(this);
  }

  ~SDL3Texture2D() override {
    destroyAllNative();
    auto& list = m_state.textures;
    list.erase(std::remove(list.begin(), list.end(), this), list.end());
  }

  std::uint64_t handle() const noexcept override { return m_handle; }

  std::uint32_t width() const noexcept override { return m_width; }

  std::uint32_t height() const noexcept override { return m_height; }

  std::string_view debugName() const noexcept override { return m_name; }

  SDL_Texture* nativeTextureFor(SDL_Renderer* targetRenderer) {
    if (!targetRenderer || m_width == 0 || m_height == 0) {
      return nullptr;
    }
    const auto it = m_perRendererTextures.find(targetRenderer);
    if (it != m_perRendererTextures.end() && it->second != nullptr) {
      return it->second;
    }
    SDL_Texture* tex = SDL_CreateTexture(targetRenderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, static_cast<int>(m_width), static_cast<int>(m_height));
    if (!tex) {
      return nullptr;
    }
    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(tex, m_filter == TextureFilter::Linear ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
    if (!m_pixels.empty()) {
      SDL_UpdateTexture(tex, nullptr, m_pixels.data(), static_cast<int>(m_width * 4));
    }
    m_perRendererTextures[targetRenderer] = tex;
    return tex;
  }

  void releaseForRenderer(SDL_Renderer* targetRenderer) {
    const auto it = m_perRendererTextures.find(targetRenderer);
    if (it != m_perRendererTextures.end()) {
      if (it->second) {
        SDL_DestroyTexture(it->second);
      }
      m_perRendererTextures.erase(it);
    }
  }

  void uploadRGBA8(std::span<const std::byte> pixels, std::uint32_t width, std::uint32_t height) override {
    const bool sizeChanged = (width != m_width || height != m_height);
    m_width = width;
    m_height = height;
    m_pixels.assign(pixels.begin(), pixels.end());

    if (sizeChanged) {
      destroyAllNative();
      (void)nativeTextureFor(m_state.renderer);
      return;
    }

    if (m_perRendererTextures.empty()) {
      (void)nativeTextureFor(m_state.renderer);
      return;
    }

    if (!m_pixels.empty()) {
      for (const auto& [renderer, tex] : m_perRendererTextures) {
        (void)renderer;
        if (tex) {
          SDL_UpdateTexture(tex, nullptr, m_pixels.data(), static_cast<int>(m_width * 4));
        }
      }
    }
  }

private:
  void destroyAllNative() {
    for (const auto& [renderer, tex] : m_perRendererTextures) {
      (void)renderer;
      if (tex) {
        SDL_DestroyTexture(tex);
      }
    }
    m_perRendererTextures.clear();
  }

  SDL3SharedState& m_state;
  std::uint64_t m_handle = 0;
  std::uint32_t m_width = 1;
  std::uint32_t m_height = 1;
  std::string m_name;
  TextureFilter m_filter = TextureFilter::Nearest;
  std::vector<std::byte> m_pixels;
  std::unordered_map<SDL_Renderer*, SDL_Texture*> m_perRendererTextures;
};

class SDL3Pipeline final : public RenderPipeline {
public:
  SDL3Pipeline(std::uint64_t handle, const PipelineDesc& desc)
  : m_handle(handle)
  , m_name(desc.debugName)
  , m_shader(desc.shaderProgram)
  , m_blendMode(desc.blendMode) {}

  std::uint64_t handle() const noexcept override { return m_handle; }

  std::string_view debugName() const noexcept override { return m_name; }

  ShaderProgram* shaderProgram() const noexcept override { return m_shader; }

  BlendMode blendMode() const noexcept override { return m_blendMode; }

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

} // namespace glacier::render::sdl
