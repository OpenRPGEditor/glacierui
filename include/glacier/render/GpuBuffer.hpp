#pragma once
#include "glacier/render/RenderStatus.hpp"

#include "glacier/render/RenderTypes.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace glacier::render {

struct BufferDesc {
  BufferType type = BufferType::Vertex;
  BufferUsage usage = BufferUsage::Dynamic;
  std::size_t byteSize = 0;
  std::string debugName;
};

// Separate GPU primitive representing a vertex, index, or uniform buffer.
class GpuBuffer : public RenderStatus {
public:
  virtual ~GpuBuffer() = default;

  [[nodiscard]] virtual std::uint64_t handle() const noexcept = 0;
  [[nodiscard]] virtual BufferType type() const noexcept = 0;
  [[nodiscard]] virtual BufferUsage usage() const noexcept = 0;
  [[nodiscard]] virtual std::size_t byteSize() const noexcept = 0;
  [[nodiscard]] virtual std::string_view debugName() const noexcept = 0;

  virtual void upload(std::span<const std::byte> data, std::size_t offsetBytes = 0) = 0;
  virtual void resize(std::size_t newByteSize) = 0;
};

} // namespace glacier::render
