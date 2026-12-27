#pragma once

#include "glacier/core/Types.hpp"
#include <array>
#include <memory>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace glacier::render {

class ImageEffect;

// Per-draw values accessible to image effects as the GLSL vector params.
using EffectParameters = std::array<float, 4>;

enum class BackendType : std::uint8_t {
  Unavailable,
  Null,
  OpenGL,
  Vulkan,
  Direct3D12,
  Metal,
  Custom,
  Direct3D11,
};

enum class BufferType : std::uint8_t {
  Vertex,
  Index,
  Uniform,
};

enum class BufferUsage : std::uint8_t {
  Static,
  Dynamic,
  Stream,
};

enum class ShaderStage : std::uint8_t {
  Vertex,
  Fragment,
  Compute,
};

enum class TextureFilter : std::uint8_t {
  Nearest,
  Linear,
};

enum class TextureWrap : std::uint8_t {
  ClampToEdge,
  Repeat,
};

enum class BlendMode : std::uint8_t {
  Opaque,
  AlphaBlend,
  Additive,
  Subtractive, // dst.rgb - src.rgb * src.a, preserve destination alpha
  Multiply,    // dst.rgb * src.rgb, preserve destination alpha
};

struct Vertex2D {
  Vec2 position{};
  Vec2 uv{};
  std::uint32_t colorABGR = 0xFFFFFFFFu;
};

struct DrawCommand {
  std::uint32_t indexOffset = 0;
  std::uint32_t indexCount = 0;
  Rect clipRect{};
  std::uint64_t textureHandle = 0;
  bool beginLayer = false;
  float endLayerOpacity = -1.f;
  BlendMode blendMode = BlendMode::AlphaBlend;
  std::shared_ptr<const ImageEffect> effect;
  EffectParameters parameters{};
};

struct DrawList {
  std::vector<Vertex2D> vertices;
  std::vector<std::uint32_t> indices;
  std::vector<DrawCommand> commands;

  void clear() {
    vertices.clear();
    indices.clear();
    commands.clear();
  }
};

struct RenderStats {
  std::uint32_t drawCalls = 0;
  std::uint32_t vertexCount = 0;
  std::uint32_t indexCount = 0;
  std::uint64_t bufferUploads = 0;
  std::uint64_t uploadedBytes = 0;
};

enum class WindowProvider {
  SDL3,
  GLFW,
  Win32
};

[[nodiscard]] BackendType defaultBackend() noexcept;

struct RendererConfig {
  BackendType backend = defaultBackend();
  std::string customBackendName{};
  bool vsync = false;
  std::uint32_t initialWidth = 1280;
  std::uint32_t initialHeight = 720;
  std::string windowTitle = "GlacierUI";
  std::string deviceName{};
  std::uint32_t maxVertexCapacity = 65536;
  std::uint32_t maxIndexCapacity = 131072;
#ifdef _WIN32
  WindowProvider provider = WindowProvider::Win32;
#else
  WindowProvider provider = WindowProvider::SDL3;
#endif
};

[[nodiscard]] constexpr std::string_view backendTypeName(BackendType type) noexcept {
  switch (type) {
  case BackendType::Unavailable:
    return "Unavailable";
  case BackendType::Null:
    return "Null";
  case BackendType::OpenGL:
    return "OpenGL";
  case BackendType::Vulkan:
    return "Vulkan";
  case BackendType::Direct3D11:
    return "Direct3D11";
  case BackendType::Direct3D12:
    return "Direct3D12";
  case BackendType::Metal:
    return "Metal";
  case BackendType::Custom:
    return "Custom";
  }

  return "Unknown";
}

} // namespace glacier::render
