#ifndef GLACIER_RENDER_FRAME_READBACK_HPP
#define GLACIER_RENDER_FRAME_READBACK_HPP

#include <cstdint>
#include <span>
#include <vector>

namespace glacier::render {

class RenderWindow;

// OnDemand is the Vulkan default. Request pixels explicitly
// after endPass() and before present(). Changing policy discards the cached frame.
enum class FrameReadback : std::uint8_t {
  OnDemand,
  Retained,
};

// Physical framebuffer pixels, measured from the top left.
struct PixelRegion {
  std::int32_t x{};
  std::int32_t y{};
  std::int32_t width{};
  std::int32_t height{};
};

// These operations run on the rendering thread and return false on unsupported backends.
[[nodiscard]] bool setFrameReadback(RenderWindow& window, FrameReadback policy);

// Update the union of the clipped regions before present(). Unrequested pixels start
// transparent after creation, resize or a policy change. Empty requests do nothing.
[[nodiscard]] bool updateFrameCapture(RenderWindow& window, std::span<const PixelRegion> regions);

// Read the last capture, including any partial updates. This never fetches new
// pixels. RenderWindow::readPixelsRGBA8 takes an independent full screenshot.
[[nodiscard]] bool readLastCaptureRGBA8(const RenderWindow& window, std::vector<std::uint8_t>& pixels, std::uint32_t& width, std::uint32_t& height);

} // namespace glacier::render

#endif
