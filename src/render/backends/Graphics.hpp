#pragma once
#include "../platform/Surface.hpp"
#include "Staging.hpp"
#include <unordered_map>

namespace glacier::render {
struct Batch {
  int x, y, w, h;
  unsigned first, count;
  const StagedTexture2D* texture;
};

struct TextureInfo {
  int offset, width, height, linear;
};

struct Frame {
  std::vector<unsigned> pixels;
  std::unordered_map<const StagedTexture2D*, TextureInfo> textures;
  Color clear;
  std::vector<Vertex2D> vertices;
  std::span<const std::byte> indices;
  std::vector<Batch> batches;
};

struct Graphics {
  virtual ~Graphics() = default;
  virtual void render(const Frame&, unsigned, unsigned) = 0;
  virtual void present() = 0;

  virtual bool read(std::vector<uint8_t>&) { return false; }
};

std::unique_ptr<Graphics> createGL(Surface&);
std::unique_ptr<Graphics> createVulkan(Surface&);
std::unique_ptr<Graphics> createDX(Surface&, bool, bool);
} // namespace glacier::render
