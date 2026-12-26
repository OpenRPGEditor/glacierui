#include "glacier/render/platform/DisplayMetrics.hpp"
#include "render/backends/Graphics.hpp"
#include "ShaderCache.hpp"
#include "ShaderCompiler.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <epoxy/gl.h>
#include <epoxy/gl_generated.h>
#include <format>
#include <utility>

namespace glacier::render {
namespace {
class OpenGL final : public Graphics {
  Surface& window;
  GLuint program = 0;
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

  bool activate() {
    if (window.current()) {
      return true;
    }

    error = "OpenGL context activation failed";
    return false;
  }

  void attach(GLenum type, const char* source, std::span<const unsigned> binary, bool specialize) {
    auto shader = glCreateShader(type);
    if (specialize) {
      glShaderBinary(1, &shader, GL_SHADER_BINARY_FORMAT_SPIR_V, binary.data(), binary.size_bytes());
      glSpecializeShaderARB(shader, "main", 0, nullptr, nullptr);
    } else {
      glShaderSource(shader, 1, &source, nullptr);
      glCompileShader(shader);
    }

    glAttachShader(program, shader);
    glDeleteShader(shader);
  }

public:
  explicit OpenGL(Surface& s)
  : window(s) {
    if (!activate()) {
      return;
    }

    bool specialize = epoxy_has_gl_extension("GL_ARB_gl_spirv") && !std::getenv("GLACIER_FORCE_GLSL");
    auto* renderer = glGetString(GL_RENDERER);
    auto* version = glGetString(GL_VERSION);
    if (!renderer || !version) {
      error = "OpenGL driver information unavailable";
      return;
    }

    std::string identity(reinterpret_cast<const char*>(renderer));
    identity += reinterpret_cast<const char*>(version);
    const auto vertex = compileShader(ShaderStageKind::Vertex, ShaderTarget::OpenGL);
    const auto fragment = compileShader(ShaderStageKind::Fragment, ShaderTarget::OpenGL);
    if (!vertex.error.empty() || !fragment.error.empty()) {
      error = vertex.error.empty() ? fragment.error : vertex.error;
      return;
    }

    if (specialize) {
      program = glCreateProgram();
      attach(GL_VERTEX_SHADER, vertex.source.c_str(), vertex.spirv, true);
      attach(GL_FRAGMENT_SHADER, fragment.source.c_str(), fragment.spirv, true);
      glLinkProgram(program);
      GLint ok;
      glGetProgramiv(program, GL_LINK_STATUS, &ok);
      if (!ok) {
        glDeleteProgram(program);
        specialize = false;
      } else {
        fprintf(stderr, "GlacierUI GL %s (SPIR-V%s)\n", glGetString(GL_RENDERER), vertex.cached && fragment.cached ? " cache" : "");
      }
    }

    if (!specialize) {
      ShaderCache fallback("gl-glsl", identity + vertex.source + fragment.source, vertex.spirv, fragment.spirv);
      auto bytes = fallback.load();
      GLint linked = 0;
      if (bytes.size() > 4) {
        GLenum format;
        memcpy(&format, bytes.data(), 4);
        program = glCreateProgram();
        glProgramBinary(program, format, bytes.data() + 4, GLsizei(bytes.size() - 4));
        glGetProgramiv(program, GL_LINK_STATUS, &linked);
        if (!linked) {
          glDeleteProgram(program);
        }
      }

      while (!linked) {
        program = glCreateProgram();
        glProgramParameteri(program, GL_PROGRAM_BINARY_RETRIEVABLE_HINT, GL_TRUE);
        attach(GL_VERTEX_SHADER, vertex.source.c_str(), vertex.spirv, specialize);
        attach(GL_FRAGMENT_SHADER, fragment.source.c_str(), fragment.spirv, specialize);
        glLinkProgram(program);
        GLint ok;
        glGetProgramiv(program, GL_LINK_STATUS, &ok);
        if (ok) {
          GLint length;
          glGetProgramiv(program, GL_PROGRAM_BINARY_LENGTH, &length);
          if (length > 0) {
            bytes.resize(length + 4);
            GLenum format;
            glGetProgramBinary(program, length, &length, &format, bytes.data() + 4);
            memcpy(bytes.data(), &format, 4);
            fallback.store(bytes);
          }

          break;
        }

        char log[1024]{};
        glGetProgramInfoLog(program, sizeof(log), nullptr, log);
        error = std::format("OpenGL UI shader link failed: {}", log);
        return;
      }

      fprintf(stderr, "GlacierUI GL %s (%s)\n", glGetString(GL_RENDERER), linked ? "cache" : specialize ? "SPIR-V" : "GLSL");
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
    for (const auto& b : f.batches) {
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
