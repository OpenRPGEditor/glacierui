#pragma once

#include "glacier/render/RenderTypes.hpp"
#include <utility>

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

  [[nodiscard]] bool isScalable() const noexcept {
    return bool(m_svg);
  }

  [[nodiscard]] Image rasterized(unsigned width, unsigned height) const;
  static Image loadPNG(const std::string& path);

  [[nodiscard]] bool isNull() const noexcept {
    return !m_pixels && !m_svg;
  }

  // Copies and filtered views share the underlying pixels or vector source.
  [[nodiscard]] bool isShared() const noexcept {
    return m_pixels.use_count() > 1 || m_svg.use_count() > 1;
  }

  // A borrowed view, valid while this image retains its storage. Rasterize
  // vector sources first to obtain pixels at the desired dimensions.
  [[nodiscard]] std::span<const std::uint8_t> rgba8() const& noexcept {
    return m_pixels ? std::span<const std::uint8_t>(*m_pixels) : std::span<const std::uint8_t>{};
  }

  std::span<const std::uint8_t> rgba8() const&& = delete;

  [[nodiscard]] unsigned width() const noexcept {
    return m_width;
  }

  [[nodiscard]] unsigned height() const noexcept {
    return m_height;
  }

  [[nodiscard]] render::TextureFilter filter() const noexcept {
    return m_filter;
  }

  [[nodiscard]] Image withFilter(render::TextureFilter filter) const noexcept {
    Image copy = *this;
    copy.m_filter = filter;
    return copy;
  }

  [[nodiscard]] const std::shared_ptr<const render::ImageEffect>& effect() const noexcept {
    return m_effect;
  }

  [[nodiscard]] const render::EffectParameters& effectParameters() const noexcept {
    return m_parameters;
  }

  [[nodiscard]] Image withEffect(std::shared_ptr<const render::ImageEffect> effect, render::EffectParameters parameters = {}) const noexcept {
    Image copy = *this;
    copy.m_effect = std::move(effect);
    copy.m_parameters = copy.m_effect ? parameters : render::EffectParameters{};
    return copy;
  }

  [[nodiscard]] Size fittedSize(Size box) const noexcept;
  [[nodiscard]] bool operator==(const Image&) const noexcept = default;

private:
  friend class render::Renderer;
  struct VectorData;
  std::shared_ptr<VectorData> m_svg;
  std::shared_ptr<const render::ImageEffect> m_effect;
  render::EffectParameters m_parameters{};
  render::TextureFilter m_filter = render::TextureFilter::Linear;
  unsigned m_width = 0;
  unsigned m_height = 0;
  std::shared_ptr<const std::vector<std::uint8_t>> m_pixels;
};
} // namespace glacier
