#ifndef GLACIER_RENDER_IMAGE_EFFECT_HPP
#define GLACIER_RENDER_IMAGE_EFFECT_HPP

#include "glacier/render/RenderTypes.hpp"

#include "glacier/render/ShaderCompiler.hpp"
#include <cstddef>

#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>

namespace glacier::render {

// A single GLSL color expression compiled into the renderer's trusted fragment
// shader. Each window owns its native program while images retain this stage.
class ImageEffect final {
public:
  static constexpr std::size_t skMaxSourceBytes = 64UZ * 1024UZ;
  static constexpr int skMaxTokens = 4096;
  static constexpr int skMaxSamples = 16;
  static constexpr int skMaxDepth = 48;

  [[nodiscard]] static std::shared_ptr<const ImageEffect> compile(BackendType backend, std::string_view source, std::string& error);

  [[nodiscard]] int tokenCount() const noexcept {
    return m_tokens;
  }

  [[nodiscard]] BackendType backend() const noexcept {
    return m_backend;
  }

  [[nodiscard]] const ShaderBinary& binary() const noexcept {
    return m_binary;
  }

  [[nodiscard]] const std::string& source() const noexcept {
    return m_source;
  }

  // Native program creation can fail after compilation, for example on a
  // detached window with a different driver. The original image still draws.
  [[nodiscard]] std::string lastError() const {
    const std::scoped_lock lock(m_mutex);
    return m_error;
  }

  void setError(std::string message) const {
    const std::scoped_lock lock(m_mutex);
    m_error = std::move(message);
  }

private:
  ImageEffect(BackendType backend, ShaderBinary binary, std::string source, int tokens)
  : m_tokens(tokens)
  , m_backend(backend)
  , m_binary(std::move(binary))
  , m_source(std::move(source)) {}

  int m_tokens;
  BackendType m_backend;
  ShaderBinary m_binary;
  std::string m_source;
  mutable std::string m_error;
  mutable std::mutex m_mutex;
};
} // namespace glacier::render

#endif
