#pragma once
#include "glacier/render/RenderStatus.hpp"

#include "glacier/render/RenderTypes.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace glacier::render {

struct TextureDesc {
  std::uint32_t width = 1;
  std::uint32_t height = 1;
  TextureFilter filter = TextureFilter::Linear;
  TextureWrap wrap = TextureWrap::ClampToEdge;
  std::string debugName;
};

// Separate GPU primitive representing a 2D image/atlas texture.
class Texture2D : public RenderStatus {
public:
  virtual ~Texture2D() = default;

  [[nodiscard]] virtual std::uint64_t handle() const noexcept = 0;
  [[nodiscard]] virtual std::uint32_t width() const noexcept = 0;
  [[nodiscard]] virtual std::uint32_t height() const noexcept = 0;
  [[nodiscard]] virtual std::string_view debugName() const noexcept = 0;

  virtual void uploadRGBA8(std::span<const std::byte> pixels, std::uint32_t width, std::uint32_t height) = 0;
};

} // namespace glacier::render
