#include "glacier/render/ImageEffect.hpp"
#include "glacier/render/platform/DisplayMetrics.hpp"
#include "render/backends/Graphics.hpp"
#include "ShaderCache.hpp"
#include "ShaderCompiler.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <epoxy/gl.h>
#include <epoxy/gl_generated.h>
#include <format>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace glacier::render {
namespace {
constexpr std::size_t gkLogCapacity = 1024;
constexpr GLint gkMaxBinarySize = 64 * 1024 * 1024;

std::string driverString(GLenum name) {
  const auto* text = glGetString(name);
  if (text == nullptr) {
    return {};
  }

  std::string value;
  while (*text != 0) {
    value.push_back(static_cast<char>(*text));
    ++text;
  }

  return value;
}

void reportProgram(const std::string& renderer, const char* source) {
  const auto line = std::format("GlacierUI GL {} ({})\n", renderer, source);
  static_cast<void>(std::fputs(line.c_str(), stderr));
}

bool attach(GLuint program, GLenum type, const CompiledShader& input, bool specialize, std::string& error) {
  const auto shader = glCreateShader(type);
  if (shader == 0) {
    error = "OpenGL shader allocation failed";
    return false;
  }

  if (specialize) {
    glShaderBinary(1, &shader, GL_SHADER_BINARY_FORMAT_SPIR_V, input.spirv.data(), static_cast<GLsizei>(input.spirv.size() * sizeof(unsigned)));
    if (epoxy_gl_version() >= 46) {
      glSpecializeShader(shader, "main", 0, nullptr, nullptr);
    } else {
      glSpecializeShaderARB(shader, "main", 0, nullptr, nullptr);
    }
  } else {
    const auto* text = input.source.c_str();
    glShaderSource(shader, 1, &text, nullptr);
    glCompileShader(shader);
  }

  GLint compiled{};
  glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
  if (compiled != 0) {
    glAttachShader(program, shader);
  } else {
    std::array<char, gkLogCapacity> log{};
    glGetShaderInfoLog(shader, static_cast<GLsizei>(log.size()), nullptr, log.data());
    error = std::format("OpenGL shader compilation failed: {}", log.data());
  }

  glDeleteShader(shader);
  return compiled != 0;
}

bool linked(GLuint program) {
  GLint status{};
  glGetProgramiv(program, GL_LINK_STATUS, &status);
  return status != 0;
}

GLuint restoreProgram(const ShaderCache& cache) {
  const auto bytes = cache.load();
  if (bytes.size() <= sizeof(GLenum)) {
    return 0;
  }

  const auto program = glCreateProgram();
  if (program == 0) {
    return 0;
  }

  GLenum format{};
  std::memcpy(&format, bytes.data(), sizeof(format));
  glProgramBinary(program, format, bytes.data() + sizeof(format), static_cast<GLsizei>(bytes.size() - sizeof(format)));
  if (linked(program)) {
    return program;
  }

  // Invalid or obsolete binaries are ordinary cache misses.
  glDeleteProgram(program);
  glGetError();
  return 0;
}

void storeProgram(GLuint program, const ShaderCache& cache) {
  GLint size{};
  glGetProgramiv(program, GL_PROGRAM_BINARY_LENGTH, &size);
  if (size <= 0 || size > gkMaxBinarySize) {
    return;
  }

  GLenum format{};
  GLsizei written{};
  std::vector<uint8_t> bytes(sizeof(format) + size);
  glGetProgramBinary(program, size, &written, &format, bytes.data() + sizeof(format));
  if (written <= 0 || written > size) {
    glGetError();
    return;
  }

  std::memcpy(bytes.data(), &format, sizeof(format));
  bytes.resize(sizeof(format) + written);
  cache.store(bytes);
}

GLuint linkProgram(const CompiledShader& vertex, const CompiledShader& fragment, std::string& error) {
  const auto vendor = driverString(GL_VENDOR);
  const auto renderer = driverString(GL_RENDERER);
  const auto version = driverString(GL_VERSION);
  if (vendor.empty() || renderer.empty() || version.empty()) {
    error = "OpenGL driver information unavailable";
    return 0;
  }

  const auto identity = std::format("v2/{}/{}/{}/{}/{}{}", vendor, renderer, version, vertex.source.size(), vertex.source, fragment.source);
  const bool spirv = (epoxy_gl_version() >= 46 || epoxy_has_gl_extension("GL_ARB_gl_spirv")) &&
                     std::getenv("GLACIER_FORCE_GLSL") == nullptr; // NOLINT(concurrency-mt-unsafe) Startup setting, unchanged while rendering.
  GLint formats{};
  glGetIntegerv(GL_NUM_PROGRAM_BINARY_FORMATS, &formats);
  for (const bool specialize : {true, false}) {
    if (specialize && !spirv) {
      continue;
    }

    error.clear();
    // SPIR-V stages are already cached. Asking for GL_PROGRAM_BINARY_LENGTH
    // on a specialized program crashes some Mesa drivers during serialization.
    std::optional<ShaderCache> cache;
    if (!specialize && formats > 0) {
      cache.emplace("gl-glsl", identity, vertex.spirv, fragment.spirv);
      if (const auto program = restoreProgram(*cache); program != 0) {
        reportProgram(renderer, "GLSL cache");
        return program;
      }
    }

    const auto program = glCreateProgram();
    if (program == 0) {
      error = "OpenGL program allocation failed";
      return 0;
    }

    if (cache) {
      glProgramParameteri(program, GL_PROGRAM_BINARY_RETRIEVABLE_HINT, GL_TRUE);
    }

    if (attach(program, GL_VERTEX_SHADER, vertex, specialize, error) && attach(program, GL_FRAGMENT_SHADER, fragment, specialize, error)) {
      glLinkProgram(program);
      if (linked(program)) {
        if (cache) {
          storeProgram(program, *cache);
        }

        reportProgram(renderer, specialize ? "SPIR-V" : "GLSL");
        return program;
      }

      std::array<char, gkLogCapacity> log{};
      glGetProgramInfoLog(program, static_cast<GLsizei>(log.size()), nullptr, log.data());
      error = std::format("OpenGL shader link failed: {}", log.data());
    }

    glDeleteProgram(program);
    if (specialize) {
      // The driver advertised SPIR-V but rejected this program. Retry its GLSL.
      glGetError();
    }
  }

  return 0;
}

class OpenGL final : public Graphics {
  Surface& window;
  GLuint program = 0;
  CompiledShader m_vertex;
  std::map<std::weak_ptr<const ImageEffect>, GLuint, std::owner_less<>> m_effects;
  GLuint vao = 0;
  GLuint buffers[4]{};
  GLuint m_framebuffer{};
  GLuint m_colorBuffer{};
  GLuint m_depthBuffer{};
  unsigned width = 0;
  unsigned height = 0;
  uint64_t pixelRevision{};
  size_t uniformStride{};
  std::vector<std::byte> uniforms;

  bool bindTarget(unsigned pixelWidth, unsigned pixelHeight) {
    glBindFramebuffer(GL_FRAMEBUFFER, m_framebuffer);
    if (m_framebuffer == 0 || (pixelWidth == width && pixelHeight == height)) {
      return true;
    }

    if (!std::in_range<GLsizei>(pixelWidth) || !std::in_range<GLsizei>(pixelHeight)) {
      error = "Offscreen dimensions exceed the OpenGL size range";
      return false;
    }

    const auto targetWidth = static_cast<GLsizei>(pixelWidth);
    const auto targetHeight = static_cast<GLsizei>(pixelHeight);

    // An offscreen EGL surface can keep its initial pixel size after a window resize.
    // Keep both the color and depth attachments at the requested backing resolution.
    glBindRenderbuffer(GL_RENDERBUFFER, m_colorBuffer);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, targetWidth, targetHeight);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, m_colorBuffer);
    glBindRenderbuffer(GL_RENDERBUFFER, m_depthBuffer);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, targetWidth, targetHeight);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, m_depthBuffer);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE || glGetError() != GL_NO_ERROR) {
      error = std::format("Could not allocate the {} × {} offscreen OpenGL framebuffer", pixelWidth, pixelHeight);
      return false;
    }

    return true;
  }

  GLuint programFor(const std::shared_ptr<const ImageEffect>& effect) {
    if (!effect) {
      return program;
    }

    const auto [entry, inserted] = m_effects.try_emplace(effect, 0);
    if (inserted) {
      std::string failure;
      const CompiledShader fragment{.source = effect->source(), .spirv = effect->binary().spirv, .error = {}};
      entry->second = linkProgram(m_vertex, fragment, failure);
      if (entry->second == 0) {
        effect->setError(std::move(failure));
      }
    }

    return entry->second != 0 ? entry->second : program;
  }

  bool activate() {
    if (window.current()) {
      return true;
    }

    error = "OpenGL context activation failed";
    return false;
  }

public:
  explicit OpenGL(Surface& s)
  : window(s) {
    if (!activate()) {
      return;
    }

    m_vertex = compileShader(ShaderStageKind::Vertex, ShaderTarget::OpenGL);
    const auto fragment = compileShader(ShaderStageKind::Fragment, ShaderTarget::OpenGL);
    if (!m_vertex.error.empty() || !fragment.error.empty()) {
      error = m_vertex.error.empty() ? fragment.error : m_vertex.error;
      return;
    }

    program = linkProgram(m_vertex, fragment, error);
    if (program == 0) {
      return;
    }

    GLint alignment = 1;
    glGetIntegerv(GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT, &alignment);
    uniformStride = (sizeof(TextureInfo) + alignment - 1) / alignment * alignment;
    if (window.metrics().platform == PlatformKind::Headless) {
      glGenFramebuffers(1, &m_framebuffer);
      glGenRenderbuffers(1, &m_colorBuffer);
      glGenRenderbuffers(1, &m_depthBuffer);
      if (m_framebuffer == 0 || m_colorBuffer == 0 || m_depthBuffer == 0) {
        error = "Offscreen OpenGL framebuffer creation failed";
        return;
      }
    }

    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glGenBuffers(4, buffers);
    glBindBuffer(GL_ARRAY_BUFFER, buffers[0]);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffers[1]);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex2D), nullptr);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex2D), (void*)offsetof(Vertex2D, uv));
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex2D), (void*)offsetof(Vertex2D, colorABGR));
    for (int i = 0; i < 3; i++) {
      glEnableVertexAttribArray(i);
    }
  }

  ~OpenGL() {
    if (!activate()) {
      return;
    }

    for (const auto& entry : m_effects) {
      glDeleteProgram(entry.second);
    }

    glDeleteFramebuffers(1, &m_framebuffer);
    glDeleteRenderbuffers(1, &m_colorBuffer);
    glDeleteRenderbuffers(1, &m_depthBuffer);
    glDeleteVertexArrays(1, &vao);
    glDeleteBuffers(4, buffers);
    glDeleteProgram(program);
  }

  void render(const Frame& f, unsigned w, unsigned h) override {
    if (!activate()) {
      return;
    }

    std::erase_if(m_effects, [](const auto& entry) {
      if (!entry.first.expired()) {
        return false;
      }

      glDeleteProgram(entry.second);
      return true;
    });

    if (!bindTarget(w, h)) {
      return;
    }

    width = w;
    height = h;
    glViewport(0, 0, w, h);
    glDisable(GL_SCISSOR_TEST);
    glClearColor(f.clear.r, f.clear.g, f.clear.b, f.clear.a);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_SCISSOR_TEST);
    glUseProgram(program);
    glBindVertexArray(vao);
    glBufferData(GL_ARRAY_BUFFER, f.vertices.size() * sizeof(Vertex2D), f.vertices.data(), GL_STREAM_DRAW);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, f.indices.size(), f.indices.data(), GL_STREAM_DRAW);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, buffers[2]);
    if (f.pixelRevision != pixelRevision) {
      glBufferData(GL_SHADER_STORAGE_BUFFER, f.pixels.size() * 4, f.pixels.data(), GL_STATIC_DRAW);
    }

    pixelRevision = f.pixelRevision;
    if (f.batches.empty()) {
      return;
    }

    // Pack the aligned uniform ranges once. A single upload avoids replacing
    // the storage backing an in-flight draw for every texture change.
    uniforms.resize(f.batches.size() * uniformStride);
    for (size_t i = 0; i < f.batches.size(); ++i) {
      const auto& info = f.batches[i].texture;
      std::memcpy(uniforms.data() + i * uniformStride, &info, sizeof(info));
    }

    glBindBuffer(GL_UNIFORM_BUFFER, buffers[3]);
    glBufferData(GL_UNIFORM_BUFFER, uniforms.size(), uniforms.data(), GL_STREAM_DRAW);
    size_t offset = 0;
    auto blend = BlendMode::AlphaBlend;
    auto current = program;
    for (const auto& b : f.batches) {
      const auto next = programFor(b.effect);
      if (current != next) {
        glUseProgram(next);
        current = next;
      }

      if (b.blend != blend) {
        blend = b.blend;
        glBlendEquationSeparate(blend == BlendMode::Subtractive ? GL_FUNC_REVERSE_SUBTRACT : GL_FUNC_ADD, GL_FUNC_ADD);
        if (blend == BlendMode::Subtractive) {
          glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ZERO, GL_ONE);
        } else if (blend == BlendMode::Multiply) {
          glBlendFuncSeparate(GL_ZERO, GL_SRC_COLOR, GL_ZERO, GL_ONE);
        } else if (blend == BlendMode::Opaque) {
          glBlendFunc(GL_ONE, GL_ZERO);
        } else {
          glBlendFuncSeparate(GL_SRC_ALPHA, blend == BlendMode::Additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA, GL_ONE, blend == BlendMode::Additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
        }
      }

      glBindBufferRange(GL_UNIFORM_BUFFER, 1, buffers[3], offset, sizeof(TextureInfo));
      offset += uniformStride;
      glScissor(b.x, h - b.y - b.h, b.w, b.h);
      glDrawElements(GL_TRIANGLES, b.count, GL_UNSIGNED_INT, reinterpret_cast<void*>(size_t(b.first) * 4));
    }
  }

  bool setVSync(bool enabled) override {
    return window.setSwapInterval(enabled);
  }

  void present() override {
    if (!activate()) {
      return;
    }

    window.swap();
  }

  bool read(std::vector<uint8_t>& p) override {
    if (!activate()) {
      return false;
    }

    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_framebuffer);
    size_t stride = width * 4;
    p.resize(stride * height);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, p.data());
    for (unsigned y = 0; y < height / 2; y++) {
      std::swap_ranges(p.begin() + stride * y, p.begin() + stride * (y + 1), p.begin() + stride * (height - y - 1));
    }

    return glGetError() == GL_NO_ERROR;
  }
};
} // namespace

std::unique_ptr<Graphics> createGL(Surface& s) {
  return std::make_unique<OpenGL>(s);
}
} // namespace glacier::render
