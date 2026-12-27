#pragma once
#include "glacier/render/FrameReadback.hpp"
#include "glacier/render/ImageEffect.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "platform/Surface.hpp"
#include "Staging.hpp"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <unordered_map>

namespace glacier::render {
struct TextureInfo {
  int offset;
  int width;
  int height;
  int linear;
  EffectParameters parameters{};
};

static_assert(offsetof(TextureInfo, parameters) == 16 && sizeof(TextureInfo) == 32);

struct Batch {
  int x;
  int y;
  int w;
  int h;
  unsigned first;
  unsigned count;
  TextureInfo texture;
  BlendMode blend;
  std::shared_ptr<const ImageEffect> effect;
};

struct Frame {
  // Each window retains the last packed texture buffer. Reuse a range only
  // if its handle, revision and offset still match, even after reordering.
  struct Range {
    uint64_t handle;
    uint64_t revision;
    size_t offset;
    bool operator==(const Range&) const = default;
  };

  std::vector<Range> ranges;
  std::vector<unsigned> pixels{~0u};
  size_t used = 1;
  size_t rangeCount{};
  uint64_t pixelRevision = 1;
  std::unordered_map<const StagedTexture2D*, TextureInfo> textures;
  Color clear;
  std::vector<Vertex2D> vertices;
  std::span<const std::byte> indices;
  std::vector<Batch> batches;
};

struct Graphics {
  std::string error;
  virtual ~Graphics() = default;
  virtual void render(const Frame&, unsigned, unsigned) = 0;

  virtual bool setVSync(bool) {
    return false;
  }

  virtual void present() = 0;

  virtual bool setFrameReadback(FrameReadback /*policy*/) {
    return false;
  }

  virtual void invalidateCapture() {}

  virtual bool updateFrameCapture(std::span<const PixelRegion> /*regions*/) {
    return false;
  }

  virtual bool readLastCapture(std::vector<std::uint8_t>& /*pixels*/) {
    return false;
  }

  virtual bool read(std::vector<uint8_t>&) {
    return false;
  }
};

std::unique_ptr<Graphics> createGL(Surface&);
std::unique_ptr<Graphics> createVulkan(Surface&);
std::unique_ptr<Graphics> createDX(Surface&, bool, bool);
} // namespace glacier::render
