#include "glacier/core/Image.hpp"
#include "glacier/core/Resource.hpp"

#include <cmath>
#include <filesystem>
#include <mutex>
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
  std::vector<Image> cache;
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
  for (const auto& item : m_svg->cache) {
    if (item.width() == width && item.height() == height) {
      return item.withFilter(m_filter);
    }
  }
  std::vector<std::uint32_t> argb(width * height);
  std::unique_ptr<cairo_surface_t, decltype(&cairo_surface_destroy)> surface(
      cairo_image_surface_create_for_data(reinterpret_cast<unsigned char*>(argb.data()), CAIRO_FORMAT_ARGB32, width, height, width * 4), cairo_surface_destroy);
  std::unique_ptr<cairo_t, decltype(&cairo_destroy)> context(cairo_create(surface.get()), cairo_destroy);
  RsvgRectangle viewport{0, 0, double(width), double(height)};
  if (!rsvg_handle_render_document(m_svg->handle.get(), context.get(), &viewport, nullptr) || cairo_status(context.get()) != CAIRO_STATUS_SUCCESS) {
    return {};
  }
  cairo_surface_flush(surface.get());
  auto rgba = std::make_shared<std::vector<std::uint8_t>>(argb.size() * 4);
  size_t index = 0;
  for (auto pixel : argb) {
    const unsigned alpha = pixel >> 24;
    for (unsigned shift : {16u, 8u, 0u}) {
      (*rgba)[index++] = alpha ? util::min(255u, (((pixel >> shift) & 255u) * 255u + alpha / 2) / alpha) : 0;
    }
    (*rgba)[index++] = alpha;
  }
  Image result;
  result.m_width = width;
  result.m_height = height;
  result.m_pixels = std::move(rgba);
  if (m_svg->cache.size() >= 4) {
    m_svg->cache.erase(m_svg->cache.begin());
  }
  m_svg->cache.push_back(result);
  return result.withFilter(m_filter);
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
