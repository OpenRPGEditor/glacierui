#pragma once

#include "glacier/render/RenderTypes.hpp"

#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace glacier {
namespace render {
class Renderer;
}

// Immutable, shared RGBA8 pixels. Each renderer owns its own GPU copy.
class Image {
public:
  static Image fromRGBA8(unsigned width, unsigned height, std::span<const std::uint8_t> pixels);
  static Image loadSVG(const std::string& path, std::optional<Color> tint = {});

  [[nodiscard]] bool isScalable() const noexcept { return bool(m_svg); }

  [[nodiscard]] Image rasterized(unsigned width, unsigned height) const;
  static Image loadPNG(const std::string& path);

  [[nodiscard]] bool isNull() const noexcept { return !m_pixels && !m_svg; }

  [[nodiscard]] unsigned width() const noexcept { return m_width; }

  [[nodiscard]] unsigned height() const noexcept { return m_height; }

  [[nodiscard]] render::TextureFilter filter() const noexcept { return m_filter; }
  [[nodiscard]] Image withFilter(render::TextureFilter filter) const noexcept {
    Image copy = *this;
    copy.m_filter = filter;
    return copy;
  }

  [[nodiscard]] Size fittedSize(Size box) const noexcept;
  [[nodiscard]] bool operator==(const Image&) const noexcept = default;

private:
  friend class render::Renderer;
  struct VectorData;
  std::shared_ptr<VectorData> m_svg;
  render::TextureFilter m_filter = render::TextureFilter::Linear;
  unsigned m_width = 0;
  unsigned m_height = 0;
  std::shared_ptr<const std::vector<std::uint8_t>> m_pixels;
};
} // namespace glacier
