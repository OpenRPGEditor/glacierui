#include "glacier/core/Image.hpp"
#include "glacier/core/Resource.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <mutex>
#include <unordered_map>
#if GLACIER_HAVE_SVG
#include <librsvg/rsvg.h>
#endif
#include <png.h>

namespace glacier {
namespace {
bool validSize(unsigned width, unsigned height) {
  constexpr unsigned maxPixels = 4096 * 4096;
  return width && height && width <= maxPixels / height;
}
} // namespace

#if GLACIER_HAVE_SVG
struct Image::VectorData {
  std::unique_ptr<RsvgHandle, decltype(&g_object_unref)> handle{nullptr, g_object_unref};
  std::mutex mutex;
  // Retain the four most recently requested sizes. An evicted raster can
  // still belong to a widget, so keep a weak reference until its last release.
  std::vector<Image> cache;
  std::unordered_map<std::uint64_t, std::weak_ptr<const std::vector<std::uint8_t>>> borrowed;

  static std::uint64_t key(unsigned width, unsigned height) {
    return (std::uint64_t(width) << 32) | height;
  }

  void retain(const Image& image) {
    std::erase_if(borrowed, [](const auto& entry) {
      return entry.second.expired();
    });

    if (cache.size() >= 4) {
      const auto& oldest = cache.front();
      if (oldest.isShared()) {
        borrowed[key(oldest.width(), oldest.height())] = oldest.m_pixels;
      }

      cache.erase(cache.begin());
    }

    cache.push_back(image);
  }
};
#endif

Image Image::loadSVG(const std::string& path, std::optional<Color> tint) {
#if GLACIER_HAVE_SVG
  auto bytes = Resource::read(path.starts_with(":/") ? path : ":/" + path);
  std::error_code ec;
  const auto file = path.starts_with("assets/") && !std::filesystem::exists(path, ec) ? (std::filesystem::path(GLACIER_ASSET_ROOT) / path).string() : path;
  auto data = std::make_shared<VectorData>();
  data->handle.reset(bytes ? rsvg_handle_new_from_data(bytes->data(), bytes->size(), nullptr) : rsvg_handle_new_from_file(file.c_str(), nullptr));
  if (!data->handle) {
    return {};
  }

  if (tint) {
    const auto color = tint->toABGR32();
    const auto style = "svg { fill: rgb(" + std::to_string(color & 255) + "," + std::to_string((color >> 8) & 255) + "," + std::to_string((color >> 16) & 255) +
                       "); fill-opacity: " + std::to_string(util::clamp(tint->a, 0.f, 1.f)) + "; }";
    if (!rsvg_handle_set_stylesheet(data->handle.get(), reinterpret_cast<const guint8*>(style.data()), style.size(), nullptr)) {
      return {};
    }
  }

  double width = 0;
  double height = 0;
  if (!rsvg_handle_get_intrinsic_size_in_pixels(data->handle.get(), &width, &height)) {
    gboolean hasViewBox = false;
    RsvgRectangle box{};
    rsvg_handle_get_intrinsic_dimensions(data->handle.get(), nullptr, nullptr, nullptr, nullptr, &hasViewBox, &box);
    if (!hasViewBox) {
      return {};
    }

    width = box.width;
    height = box.height;
  }

  if (!(width > 0 && height > 0 && width <= 65536 && height <= 65536)) {
    return {};
  }

  Image result;
  result.m_width = static_cast<unsigned>(std::ceil(width));
  result.m_height = static_cast<unsigned>(std::ceil(height));
  result.m_svg = std::move(data);
  return result;
#else
  (void)tint;
  (void)path;
  return {};
#endif
}

Image Image::rasterized(unsigned width, unsigned height) const {
  if (!m_svg) {
    return *this;
  }
#if GLACIER_HAVE_SVG
  if (!validSize(width, height)) {
    return {};
  }

  std::lock_guard lock(m_svg->mutex);
  auto& cache = m_svg->cache;
  for (auto it = cache.begin(); it != cache.end(); ++it) {
    if (it->width() == width && it->height() == height) {
      std::rotate(it, it + 1, cache.end());
      return cache.back().withFilter(m_filter).withEffect(m_effect, m_parameters);
    }
  }

  Image result;
  result.m_width = width;
  result.m_height = height;
  if (const auto it = m_svg->borrowed.find(VectorData::key(width, height)); it != m_svg->borrowed.end()) {
    result.m_pixels = it->second.lock();
    m_svg->borrowed.erase(it);
    if (result.m_pixels) {
      m_svg->retain(result);
      return result.withFilter(m_filter).withEffect(m_effect, m_parameters);
    }
  }

  // Supersample icons on a 4x4 grid. Keep the working surface bounded
  // for large artwork and only retain the resolved pixels in the cache.
  const unsigned samples = width <= 256 && height <= 256 ? 4 : 1;
  const unsigned stride = width * samples;
  const unsigned rows = height * samples;
  std::vector<std::uint32_t> argb(stride * rows);
  std::unique_ptr<cairo_surface_t, decltype(&cairo_surface_destroy)> surface(
      cairo_image_surface_create_for_data(reinterpret_cast<unsigned char*>(argb.data()), CAIRO_FORMAT_ARGB32, stride, rows, stride * 4), cairo_surface_destroy);
  std::unique_ptr<cairo_t, decltype(&cairo_destroy)> context(cairo_create(surface.get()), cairo_destroy);
  RsvgRectangle viewport{0, 0, double(stride), double(rows)};
  if (!rsvg_handle_render_document(m_svg->handle.get(), context.get(), &viewport, nullptr) || cairo_status(context.get()) != CAIRO_STATUS_SUCCESS) {
    return {};
  }

  cairo_surface_flush(surface.get());
  // Cairo stores premultiplied channels. Resolve coverage before converting
  // to straight RGBA so transparent samples cannot darken the silhouette.
  const unsigned count = samples * samples;
  auto rgba = std::make_shared<std::vector<std::uint8_t>>(width * height * 4);
  size_t index = 0;
  for (unsigned y = 0; y < rows; y += samples) {
    for (unsigned x = 0; x < stride; x += samples) {
      unsigned red = 0;
      unsigned green = 0;
      unsigned blue = 0;
      unsigned alpha = 0;
      for (unsigned j = 0; j < samples; ++j) {
        for (unsigned i = 0; i < samples; ++i) {
          const auto pixel = argb[(y + j) * stride + x + i];
          red += (pixel >> 16) & 255u;
          green += (pixel >> 8) & 255u;
          blue += pixel & 255u;
          alpha += pixel >> 24;
        }
      }

      for (unsigned channel : {red, green, blue}) {
        (*rgba)[index++] = alpha ? util::min(255u, (channel * 255u + alpha / 2) / alpha) : 0;
      }

      (*rgba)[index++] = (alpha + count / 2) / count;
    }
  }

  result.m_pixels = std::move(rgba);
  m_svg->retain(result);
  return result.withFilter(m_filter).withEffect(m_effect, m_parameters);
#else
  (void)width;
  (void)height;
  return {};
#endif
}

Image Image::fromRGBA8(unsigned width, unsigned height, std::span<const std::uint8_t> pixels) {
  if (!validSize(width, height) || pixels.size() != width * height * 4) {
    return {};
  }

  Image image;
  image.m_width = width;
  image.m_height = height;
  image.m_pixels = std::make_shared<const std::vector<std::uint8_t>>(pixels.begin(), pixels.end());
  return image;
}

Image Image::loadPNG(const std::string& path) {
  png_image png{};
  png.version = PNG_IMAGE_VERSION;
  const auto guard = std::unique_ptr<png_image, decltype(&png_image_free)>(&png, png_image_free);
  auto bytes = Resource::read(path.starts_with(":/") ? path : ":/" + path);
  std::error_code ec;
  const auto file = path.starts_with("assets/") && !std::filesystem::exists(path, ec) ? (std::filesystem::path(GLACIER_ASSET_ROOT) / path).string() : path;
  if (!(bytes ? png_image_begin_read_from_memory(&png, bytes->data(), bytes->size()) : png_image_begin_read_from_file(&png, file.c_str())) || !validSize(png.width, png.height)) {
    return {};
  }

  png.format = PNG_FORMAT_RGBA;
  auto pixels = std::make_shared<std::vector<std::uint8_t>>(PNG_IMAGE_SIZE(png));
  if (!png_image_finish_read(&png, nullptr, pixels->data(), 0, nullptr)) {
    return {};
  }

  Image image;
  image.m_width = png.width;
  image.m_height = png.height;
  image.m_pixels = std::move(pixels);
  return image;
}

Size Image::fittedSize(Size box) const noexcept {
  if (isNull() || box.width <= 0 || box.height <= 0) {
    return {};
  }

  const float w = static_cast<float>(m_width);
  const float h = static_cast<float>(m_height);
  const float scale = util::min(box.width / w, box.height / h);
  return {w * scale, h * scale};
}
} // namespace glacier
