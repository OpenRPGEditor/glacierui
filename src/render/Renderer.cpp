#include "glacier/render/Renderer.hpp"
#ifdef GLACIER_HAVE_VULKAN
#include "render/Native.hpp"
#endif
#include "glacier/core/Application.hpp"
#include "glacier/core/Font.hpp"
#include "glacier/core/TextShaper.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/BackendRegistry.hpp"
#include "glacier/render/backends/null/NullBackend.hpp"
#include "glacier/render/ImageEffect.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/util/Utilities.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

namespace glacier::render {

bool RenderWindow::setIcon(const Image& icon) {
  if (icon.isNull() || icon.width() != icon.height() || !isNativeWindow()) {
    return false;
  }

  const auto bitmap = icon.rasterized(256, 256);
  return !bitmap.rgba8().empty() && applyIcon(bitmap);
}

void RenderWindow::schedule(RenderJob job) {
  if (!job.run) {
    return;
  }

  std::lock_guard lock(m_jobMutex);
  m_jobs.emplace_back(std::move(job));
}

void RenderWindow::runJobs(Renderer& renderer, RenderStage stage) {
  std::vector<RenderJob> pending;
  {
    std::lock_guard lock(m_jobMutex);
    for (auto& job : m_jobs) {
      if (job.stage == stage) {
        pending.emplace_back(std::move(job));
      }
    }

    std::erase_if(m_jobs, [stage](const RenderJob& job) {
      return job.stage == stage;
    });
  }

  for (auto& job : pending) {
    job.run(renderer, *this);
  }
}

namespace {

Vec2 cubicBezier(Vec2 a, Vec2 b, Vec2 c, Vec2 d, float t) {
  const float u = 1.f - t;
  return util::mul(a, u * u * u) + util::mul(b, 3 * u * u * t) + util::mul(c, 3 * u * t * t) + util::mul(d, t * t * t);
}

// Adjacent sections share their edge, including the one-pixel coverage fringe.
void joinSections(DrawList& list, std::uint32_t a, std::uint32_t b, unsigned count) {
  for (unsigned j = 1; j < count; ++j, ++a, ++b) {
    list.indices.insert(list.indices.end(), {a, b, b + 1, a, b + 1, a + 1});
  }
}
} // namespace

struct Renderer::FontAtlas {
  static constexpr unsigned skExtent = 1024;

  struct VisibleRange {
    Vec2 origin{};
    Rect clip{};
    float scale{};
    Vec2 start{};
    size_t first{};
    size_t end{};
  };

  struct InkLimits {
    float scale{};
    float minBearing{};
    float maxBearing{};
    float maxWidth{};
    float minOffset{};
    bool forward{true};

    void include(const Rect& bounds) {
      minBearing = util::min(minBearing, bounds.x);
      maxBearing = util::max(maxBearing, bounds.x);
      maxWidth = util::max(maxWidth, bounds.width);
    }

    [[nodiscard]] bool pastEnd(float penX, const Rect& clip) const {
      // A later mark may reach back over its base. Only stop when even the
      // leftmost possible ink is clipped and the pen cannot move backwards.
      return forward && std::round((penX + minOffset + (minBearing / scale)) * scale) / scale >= clip.right();
    }

    [[nodiscard]] bool outside(float penX, const Rect& clip) const {
      // Match device rounding in drawRun. Bearings can extend past either advance.
      const auto left = std::round((penX + (minBearing / scale)) * scale) / scale;
      if (left >= clip.right()) {
        return true;
      }

      const auto right = std::round((penX + (maxBearing / scale)) * scale) / scale;
      return right + (maxWidth / scale) <= clip.x;
    }
  };

  struct LongText {
    std::string text;
    ShapedRun run;
    // The same value can appear in a property cell and its editor.
    std::array<VisibleRange, 2> ranges{};
    InkLimits limits{};

    [[nodiscard]] size_t bytes() const {
      return text.capacity() + (run.glyphs.capacity() * sizeof(ShapedGlyph));
    }
  };

  std::list<LongText> lines;
  size_t lineBytes{};
  std::uint64_t revision{};

  const ShapedRun& defaultRun(std::string_view text, const FontManager& fonts, ShapedRun& temporary) {
    // Short strings already use FontManager's cache.
    constexpr size_t shortLimit = 512;
    constexpr size_t byteLimit = 16UZ * 1024 * 1024;
    constexpr size_t lineLimit = 32;
    if (text.size() <= shortLimit || text.size() > byteLimit / sizeof(ShapedGlyph)) {
      temporary = fonts.shape(text);
      return temporary;
    }

    if (revision != fonts.metricsRevision()) {
      lines.clear();
      lineBytes = 0;
      revision = fonts.metricsRevision();
    }

    for (auto it = lines.begin(); it != lines.end(); ++it) {
      if (it->text == text) {
        lines.splice(lines.begin(), lines, it);
        return lines.front().run;
      }
    }

    LongText line{.text = std::string(text), .run = fonts.shape(text)};
    const auto bytes = line.bytes();
    if (bytes > byteLimit) {
      temporary = std::move(line.run);
      return temporary;
    }

    while (lines.size() >= lineLimit || lineBytes + bytes > byteLimit) {
      lineBytes -= lines.back().bytes();
      lines.pop_back();
    }

    lineBytes += bytes;
    return lines.emplace_front(std::move(line)).run;
  }

  struct Page {
    std::unique_ptr<Texture2D> texture;
    std::vector<std::byte> pixels = std::vector<std::byte>(skExtent * skExtent * 4);
    unsigned x = 1;
    unsigned y = 1;
    unsigned row = 0;
    bool dirty = false;
  };

  struct Entry {
    Rect bounds;
    Vec2 uv0;
    Vec2 uv1;
    std::uint64_t handle = 0;
  };

  using Key = std::tuple<std::uint32_t, std::uint32_t, int, FontHinting, bool, FontWeight, bool>;
  std::map<Key, Entry> entries;
  std::vector<Page> pages;
  RenderDevice& device;

  explicit FontAtlas(RenderDevice& dev)
  : device(dev) {
    addPage();
  }

  bool addPage() {
    auto texture = device.createTexture({.width = skExtent, .height = skExtent, .filter = TextureFilter::Nearest, .debugName = "GlacierUI.Glyphs"});
    if (!texture) {
      return false;
    }

    pages.emplace_back().texture = std::move(texture);
    return true;
  }

  const Entry& lookup(const ShapedGlyph& glyph, const FontDescriptor& font) {
    const Key key{glyph.faceId, glyph.glyphId, static_cast<int>(std::round(font.pointSize * 2)), font.hinting, font.subpixelAA, font.weight, font.supersample};
    if (auto it = entries.find(key); it != entries.end()) {
      return it->second;
    }

    const auto bitmap = FontManager::current().rasterize(glyph, font);
    auto& entry = entries[key];
    if (!bitmap.width || !bitmap.height || bitmap.width >= skExtent - 1 || bitmap.height >= skExtent - 1) {
      return entry;
    }

    auto& last = pages.back();
    if (last.x + bitmap.width >= skExtent) {
      last.x = 1;
      last.y += last.row + 2;
      last.row = 0;
    }

    if (last.y + bitmap.height >= skExtent && !addPage()) {
      return entry;
    }

    auto& page = pages.back();
    for (unsigned y = 0; y < bitmap.height; ++y) {
      for (unsigned x = 0; x < bitmap.width; ++x) {
        auto alpha = bitmap.coverage[y * bitmap.width + x];
        if (!font.subpixelAA) {
          alpha = alpha >= 128 ? 255 : 0;
        }

        const auto index = 4 * ((page.y + y) * skExtent + page.x + x);
        page.pixels[index] = page.pixels[index + 1] = page.pixels[index + 2] = std::byte{255};
        page.pixels[index + 3] = std::byte{alpha};
      }
    }

    constexpr float unit = 1.f / skExtent;
    entry = {{static_cast<float>(bitmap.left), -static_cast<float>(bitmap.top), static_cast<float>(bitmap.width), static_cast<float>(bitmap.height)},
             {static_cast<float>(page.x) * unit, static_cast<float>(page.y) * unit},
             {static_cast<float>(page.x + bitmap.width) * unit, static_cast<float>(page.y + bitmap.height) * unit},
             page.texture->handle()};
    page.x += bitmap.width + 2;
    page.row = util::max(page.row, bitmap.height);
    page.dirty = true;
    return entry;
  }

  void upload() {
    for (auto& page : pages) {
      if (page.dirty) {
        page.texture->uploadRGBA8(page.pixels, skExtent, skExtent);
        page.dirty = false;
      }
    }
  }
};

Renderer::~Renderer() = default;

Texture2D& Renderer::fontPage() noexcept {
  return *m_atlas->pages.front().texture;
}

Renderer::Renderer(const RendererConfig& config)
: m_device(BackendRegistry::instance().createDevice(config, m_diagnostics)) {
  initialize(config);
}

Renderer::Renderer(std::unique_ptr<RenderDevice> device, const RendererConfig& config)
: m_device(std::move(device)) {
  initialize(config);
}

void Renderer::initialize(const RendererConfig& config) {
  if (m_device && !m_device->diagnostics().hasErrors() && initializePrimitives(config)) {
    return;
  }

  if (!m_diagnostics.hasErrors()) {
    if (m_device && m_device->diagnostics().hasErrors()) {
      m_diagnostics = m_device->diagnostics();
    } else {
      m_diagnostics.error("Renderer initialization failed: {}", m_device ? "incomplete device resources" : "missing render device");
    }
  }

  // Release children before the owning backend, including on partial setup.
  m_atlas.reset();
  m_whiteTexture.reset();
  m_uiPipeline.reset();
  m_uiShader.reset();
  m_uniformBuffer.reset();
  m_indexBuffer.reset();
  m_vertexBuffer.reset();
  m_window.reset();
  m_device = std::make_unique<NullRenderDevice>();
  initializePrimitives({.backend = BackendType::Null, .initialWidth = config.initialWidth, .initialHeight = config.initialHeight, .windowTitle = config.windowTitle});
  m_window->close();
}

bool Renderer::initializePrimitives(const RendererConfig& config) {
  std::string effectiveDeviceName = config.deviceName;
  std::string effectiveTitle = config.windowTitle;
  if (const Application* app = Application::instance()) {
    if (effectiveDeviceName.empty()) {
      effectiveDeviceName = app->deviceName();
    }

    if (effectiveTitle == "GlacierUI" && !app->applicationName().empty()) {
      effectiveTitle = std::string(app->applicationName());
    }
  }

  if (!effectiveDeviceName.empty()) {
    m_device->setDeviceName(std::move(effectiveDeviceName));
  }

  m_window = m_device->createWindow(RenderWindowDesc{
      .title = effectiveTitle,
      .width = config.initialWidth,
      .height = config.initialHeight,
      .vsync = config.vsync,
  });

  if (!m_window || !m_window->isOpen()) {
    return false;
  }

  m_vertexBuffer = m_device->createBuffer(BufferDesc{
      .type = BufferType::Vertex,
      .usage = BufferUsage::Stream,
      .byteSize = static_cast<std::size_t>(config.maxVertexCapacity) * sizeof(Vertex2D),
      .debugName = "GlacierUI.VertexBuffer",
  });

  m_indexBuffer = m_device->createBuffer(BufferDesc{
      .type = BufferType::Index,
      .usage = BufferUsage::Stream,
      .byteSize = static_cast<std::size_t>(config.maxIndexCapacity) * sizeof(std::uint32_t),
      .debugName = "GlacierUI.IndexBuffer",
  });

  m_uniformBuffer = m_device->createBuffer(BufferDesc{
      .type = BufferType::Uniform,
      .usage = BufferUsage::Dynamic,
      .byteSize = 16 * sizeof(float),
      .debugName = "GlacierUI.ProjectionUniform",
  });

  m_uiShader = m_device->createShaderProgram(ShaderProgramDesc{
      .debugName = "GlacierUI.Basic2DShader",
      .stages = {},
      .builtInUI = true,
  });

  if (!m_vertexBuffer || !m_indexBuffer || !m_uniformBuffer || !m_uiShader) {
    return false;
  }

  if (!m_uiShader->isLinked()) {
    m_diagnostics.error("UI shader link failed: {}", m_uiShader->lastError());
    return false;
  }

  m_uiPipeline = m_device->createPipeline(PipelineDesc{
      .debugName = "GlacierUI.Basic2DPipeline",
      .shaderProgram = m_uiShader.get(),
      .blendMode = BlendMode::AlphaBlend,
      .scissorTest = true,
      .depthTest = false,
      .cullBackFaces = false,
  });

  m_whiteTexture = m_device->createTexture(TextureDesc{
      .width = 1,
      .height = 1,
      .filter = TextureFilter::Nearest,
      .wrap = TextureWrap::ClampToEdge,
      .debugName = "GlacierUI.WhitePixel",
  });

  if (!m_whiteTexture || !m_uiPipeline) {
    return false;
  }

  const std::array<std::byte, 4> whitePixel{
      std::byte{0xFF},
      std::byte{0xFF},
      std::byte{0xFF},
      std::byte{0xFF},
  };

  m_whiteTexture->uploadRGBA8(whitePixel, 1, 1);

  if (m_whiteTexture->diagnostics().hasErrors()) {
    return false;
  }

  m_atlas = std::make_unique<FontAtlas>(*m_device);
  return !m_atlas->pages.empty() && !m_device->diagnostics().hasErrors();
}

void Renderer::updateProjectionUniform() {
  const RenderWindow& activeWin = m_activeWindow ? *m_activeWindow : *m_window;
  const float w = util::max(1.0f, activeWin.displayMetrics().logicalViewportWidth());
  const float h = util::max(1.0f, activeWin.displayMetrics().logicalViewportHeight());
  const std::array<float, 16> ortho{
      2.0f / w, 0.0f, 0.0f, 0.0f, 0.0f, -2.0f / h, 0.0f, 0.0f, 0.0f, 0.0f, -1.0f, 0.0f, -1.0f, 1.0f, 0.0f, 1.0f,
  };

  m_uniformBuffer->upload(std::as_bytes(std::span<const float>(ortho)));
  m_uiShader->setUniformMat4("uProjection", ortho);
}

void Renderer::beginFrame(const Theme& theme) {
  beginFrame(*m_window, theme);
}

void Renderer::endFrame(bool presentFrame) {
  endFrame(*m_window, presentFrame);
}

void Renderer::beginFrame(RenderWindow& targetWindow, const Theme& theme, FrameClock::time_point time) {
  m_frameTime = time;
  m_activeWindow = &targetWindow;
  targetWindow.cursor().beginFrame();
  m_activeTheme = theme;
  const auto scale = targetWindow.displayMetrics().effectiveRenderScale();
  if (targetWindow.m_previousScale != scale) {
    m_activeTheme.metrics.transitionMs = 0.f;
  }

  targetWindow.m_previousScale = scale;
  m_backgrounds.clear();
  m_device->resetStats();
  m_drawList.clear();
  m_layerStart = 0;
  std::erase_if(m_images, [](const ImageTexture& item) {
    return item.pixels.expired();
  });

  m_clipStack.clear();
  m_clipStack.push_back(Rect{
      0.0f,
      0.0f,
      targetWindow.displayMetrics().logicalViewportWidth(),
      targetWindow.displayMetrics().logicalViewportHeight(),
  });

  targetWindow.beginPass(theme.palette.windowBg);
  updateProjectionUniform();
  targetWindow.runJobs(*this, RenderStage::Background);
}

bool Renderer::presentationPending() const {
#ifdef GLACIER_HAVE_VULKAN
  return render::presentationPending(*m_window);
#else
  return false;
#endif
}

void Renderer::endFrameAsync() {
  finishFrame(*m_window, true, true);
}

void Renderer::endFrame(RenderWindow& targetWindow, bool presentFrame) {
  finishFrame(targetWindow, presentFrame, false);
}

void Renderer::finishFrame(RenderWindow& targetWindow, bool presentFrame, [[maybe_unused]] bool background) {
  targetWindow.runJobs(*this, RenderStage::Overlay);
  targetWindow.applyCursor(targetWindow.cursor().shape());
  if (!m_drawList.vertices.empty() && !m_drawList.indices.empty()) {
    m_atlas->upload();
    m_vertexBuffer->upload(std::as_bytes(std::span<const Vertex2D>(m_drawList.vertices)));
    m_indexBuffer->upload(std::as_bytes(std::span<const std::uint32_t>(m_drawList.indices)));

    bool inLayer = false;
    for (const auto& cmd : m_drawList.commands) {
      if (cmd.beginLayer) {
        inLayer = targetWindow.beginLayer();
      }

      Texture2D* tex = m_whiteTexture.get();
      if (cmd.textureHandle != tex->handle()) {
        for (const auto& page : m_atlas->pages) {
          if (page.texture->handle() == cmd.textureHandle) {
            tex = page.texture.get();
            break;
          }
        }
      }

      if (tex->handle() != cmd.textureHandle) {
        for (const auto& image : m_images) {
          if (image.texture->handle() == cmd.textureHandle) {
            tex = image.texture.get();
            break;
          }
        }
      }

      m_device->drawIndexed(*m_uiPipeline, *m_vertexBuffer, *m_indexBuffer, tex, cmd);
      if (inLayer && cmd.endLayerOpacity >= 0.f) {
        targetWindow.endLayer(cmd.endLayerOpacity);
        inLayer = false;
      }
    }
  }

#ifdef GLACIER_HAVE_VULKAN
  if (background) {
    const std::scoped_lock lock(targetWindow.m_jobMutex);
    if (targetWindow.m_jobs.empty() && submitPresentation(targetWindow)) {
      m_activeWindow = nullptr;
      return;
    }
  }
#endif

  targetWindow.endPass();
  m_activeWindow = nullptr;
  if (presentFrame) {
    targetWindow.present();
    targetWindow.runJobs(*this, RenderStage::AfterPresent);
  }

  targetWindow.runJobs(*this, RenderStage::AfterFrame);
}

void Renderer::beginLayer() {
  m_layerStart = m_drawList.commands.size();
  m_layerBackgrounds = m_backgrounds.size();
}

void Renderer::endLayer(float opacity) {
  m_backgrounds.resize(m_layerBackgrounds);
  if (m_layerStart < m_drawList.commands.size()) {
    m_drawList.commands[m_layerStart].beginLayer = true;
    m_drawList.commands.back().endLayerOpacity = util::saturate(opacity);
  }

  m_layerStart = 0;
}

void Renderer::pushClipRect(const Rect& rect) {
  // Always intersect with the active parent clip rect using ImRect::ClipWith semantics.
  m_clipStack.push_back(util::rectClipWith(currentClipRect(), rect));
}

void Renderer::popClipRect() {
  if (m_clipStack.size() > 1) {
    m_clipStack.pop_back();
  }
}

Rect Renderer::currentClipRect() const noexcept {
  if (m_clipStack.empty()) {
    const RenderWindow& activeWin = m_activeWindow ? *m_activeWindow : *m_window;
    return {0.0f, 0.0f, activeWin.displayMetrics().logicalViewportWidth(), activeWin.displayMetrics().logicalViewportHeight()};
  }

  return m_clipStack.back();
}

void Renderer::appendQuad(const Rect& rect, const Vec2& uv0, const Vec2& uv1, const Color& color, std::uint64_t textureHandle, const std::shared_ptr<const ImageEffect>& effect,
                          const EffectParameters& parameters) {
  appendPackedQuad(rect, uv0, uv1, util::packColorABGR32(color), textureHandle, effect, parameters);
}

void Renderer::appendCommand(DrawCommand draw) {
  auto& commands = m_drawList.commands;
  // The first draw in a layer is marked only when endLayer knows its opacity.
  if (commands.size() > m_layerStart) {
    auto& last = commands.back();
    if (last.endLayerOpacity < 0 && last.textureHandle == draw.textureHandle && last.blendMode == draw.blendMode && last.clipRect == draw.clipRect && last.effect == draw.effect &&
        last.parameters == draw.parameters && last.indexOffset + last.indexCount == draw.indexOffset) {
      last.indexCount += draw.indexCount;
      return;
    }
  }

  commands.push_back(std::move(draw));
}

void Renderer::appendPackedQuad(const Rect& rect, const Vec2& uv0, const Vec2& uv1, uint32_t packed, uint64_t textureHandle, const std::shared_ptr<const ImageEffect>& effect,
                                const EffectParameters& parameters) {
  if (rect.width <= 0.0f || rect.height <= 0.0f) {
    return;
  }

  const Rect clip = currentClipRect();
  if (clip.width <= 0.0f || clip.height <= 0.0f || !util::rectOverlaps(rect, clip)) {
    return;
  }

  const auto baseVertex = static_cast<std::uint32_t>(m_drawList.vertices.size());
  const auto indexOffset = static_cast<std::uint32_t>(m_drawList.indices.size());

  m_drawList.vertices.push_back({{rect.x, rect.y}, {uv0.x, uv0.y}, packed});
  m_drawList.vertices.push_back({{rect.right(), rect.y}, {uv1.x, uv0.y}, packed});
  m_drawList.vertices.push_back({{rect.right(), rect.bottom()}, {uv1.x, uv1.y}, packed});
  m_drawList.vertices.push_back({{rect.x, rect.bottom()}, {uv0.x, uv1.y}, packed});

  m_drawList.indices.insert(m_drawList.indices.end(), {
                                                          baseVertex + 0,
                                                          baseVertex + 1,
                                                          baseVertex + 2,
                                                          baseVertex + 0,
                                                          baseVertex + 2,
                                                          baseVertex + 3,
                                                      });

  appendCommand(DrawCommand{
      .indexOffset = indexOffset,
      .indexCount = 6,
      .clipRect = clip,
      .textureHandle = textureHandle,
      .effect = effect,
      .parameters = parameters,
  });
}

void Renderer::drawVerticalGradient(const Rect& rect, const Color& top, const Color& bottom, float rounding) {
  if (rect.width <= 0 || rect.height <= 0 || !util::rectOverlaps(rect, currentClipRect())) {
    return;
  }

  const float radius = util::clamp(rounding, 0.f, util::min(rect.width, rect.height) * .5f);
  drawRoundedMesh(rect, radius, top, bottom, 0);
}

void Renderer::drawRectFilled(const Rect& rect, const Color& fill, float rounding) {
  if (rect.width <= 0.0f || rect.height <= 0.0f) {
    return;
  }

  const Rect clip = currentClipRect();
  if (clip.width <= 0.0f || clip.height <= 0.0f || !util::rectOverlaps(rect, clip)) {
    return;
  }

  if (fill.a >= .85f && rect.width >= 12.f && rect.height >= 10.f) {
    m_backgrounds.emplace_back(util::rectClipWith(rect, clip), fill);
  }

  const float r = util::clamp(rounding, 0.0f, util::min(rect.width, rect.height) * 0.5f);
  if (r <= 0.5f) {
    appendQuad(rect, {0.0f, 0.0f}, {1.0f, 1.0f}, fill, m_whiteTexture->handle());
    return;
  }

  drawRoundedMesh(rect, r, fill, fill, 0);
}

float Renderer::pixelSize() const {
  const auto scale = (m_activeWindow ? m_activeWindow : m_window.get())->displayMetrics().effectiveRenderScale();
  return 1.f / util::max(scale.x, scale.y);
}

void Renderer::drawRoundedMesh(const Rect& rect, float radius, const Color& start, const Color& end, float thickness, float blur) {
  const bool border = thickness > 0;
  const float half = util::min(rect.width, rect.height) * .5f;
  const float aa = radius > 0 ? util::min(pixelSize(), half) : 0.f;
  const float outer = aa * .5f;
  const float inner = border ? util::min(thickness, half) : 0.f;
  // Cubic approximation of a quarter circle with matching endpoint tangents.
  constexpr float k = 0.55228475f;
  const auto offset = static_cast<unsigned>(m_drawList.indices.size());
  const auto center = static_cast<unsigned>(m_drawList.vertices.size());
  if (!border) {
    m_drawList.vertices.push_back({util::rectCenter(rect), {.5f, .5f}, util::colorLerp(start, end, .5f).toABGR32()});
  }

  const auto first = static_cast<unsigned>(m_drawList.vertices.size());
  const unsigned stride = blur > 0 ? 6 : border ? 4 : 2;
  unsigned prev = first;
  const float core = border ? util::min(outer, inner * .5f) : outer;
  const float opacity = border && aa > 0 ? util::saturate(inner / aa) : 1.f;
  const unsigned segments = radius + blur > 0 ? static_cast<unsigned>(util::clamp(std::ceil(1.6f * std::sqrt((radius + blur) / pixelSize())), 3.f, 64.f)) : 1;
  constexpr std::array<Vec2, 4> axes{{{0, -1}, {1, 0}, {0, 1}, {-1, 0}}};
  for (unsigned i = 0; i < 4; ++i) {
    const Vec2 a = axes[i];
    const Vec2 b = axes[(i + 1) % 4];
    const Vec2 sign = a + b;
    const Vec2 corner{sign.x > 0 ? rect.right() : rect.x, sign.y > 0 ? rect.bottom() : rect.y};
    for (unsigned j = 0; j <= segments; ++j) {
      const auto normal = cubicBezier(a, a + util::mul(b, k), b + util::mul(a, k), b, static_cast<float>(j) / static_cast<float>(segments));
      const auto current = static_cast<unsigned>(m_drawList.vertices.size());
      const auto emit = [&](float inset, float alpha) {
        inset = util::min(inset, half);
        const float r = util::max(0.f, radius - inset);
        const Vec2 p = corner - util::mul(sign, inset + r) + util::mul(normal, r);
        const float y = (p.y - rect.y) / rect.height;
        const float t = border ? ((p.x - rect.x) / rect.width + y) * .5f : y;
        Color c = util::colorLerp(start, end, util::saturate(t));
        c.a *= alpha;
        m_drawList.vertices.push_back({p, {.5f, .5f}, c.toABGR32()});
      };

      if (blur > 0) {
        // A single feathered perimeter avoids stacking translucent fills.
        for (unsigned ring = 0; ring < stride; ++ring) {
          const float t = static_cast<float>(ring) / static_cast<float>(stride - 1);
          emit(-blur * (1.f - t), t * t);
        }
      } else {
        emit(-outer, 0);
        emit(core, opacity);
        if (border) {
          emit(inner - core, opacity);
          emit(inner + outer, 0);
        }
      }

      if (current != first) {
        joinSections(m_drawList, prev, current, stride);
        if (!border) {
          m_drawList.indices.insert(m_drawList.indices.end(), {center, prev + stride - 1, current + stride - 1});
        }
      }

      prev = current;
    }
  }

  joinSections(m_drawList, prev, first, stride);
  if (!border) {
    m_drawList.indices.insert(m_drawList.indices.end(), {center, prev + stride - 1, first + stride - 1});
  }

  appendCommand(
      {.indexOffset = offset, .indexCount = static_cast<unsigned>(m_drawList.indices.size()) - offset, .clipRect = currentClipRect(), .textureHandle = m_whiteTexture->handle(), .effect = {}});
}

void Renderer::drawRectBorder(const Rect& rect, const Color& border, float thickness, float rounding) {
  if (m_activeTheme.palette.systemColors) {
    drawRectBorderGradient(rect, border, border, thickness, rounding);
    return;
  }

  const Color start = util::colorLerp(border, m_activeTheme.palette.accent, 0.35f);
  const Color end = util::colorLerp(border, Color::rgba(0.0f, 0.0f, 0.0f, border.a), 0.25f);
  drawRectBorderGradient(rect, start, end, thickness, rounding);
}

void Renderer::drawRectBorderGradient(const Rect& rect, const Color& borderStart, const Color& borderEnd, float thickness, float rounding) {
  if (thickness <= 0.0f || rect.width <= 0.0f || rect.height <= 0.0f) {
    return;
  }

  const Rect clip = currentClipRect();
  if (clip.width <= 0.0f || clip.height <= 0.0f || !util::rectOverlaps(rect, clip)) {
    return;
  }

  const float halfMin = util::min(rect.width, rect.height) * .5f;
  drawRoundedMesh(rect, util::clamp(rounding, 0.f, halfMin), borderStart, borderEnd, thickness);
}

void Renderer::drawDropShadow(const Rect& rect, float rounding) {
  const StyleMetrics& m = m_activeTheme.metrics;
  if (!m.enableDropShadows || m.shadowOpacity <= 0.0f || m.shadowBlur <= 0.0f) {
    return;
  }

  const Rect shadow = util::rectTranslate(rect, {m.shadowOffsetX, m.shadowOffsetY});
  if (rect.width <= 0 || rect.height <= 0 || !util::rectOverlaps(util::rectExpandVec2(shadow, {m.shadowBlur, m.shadowBlur}), currentClipRect())) {
    return;
  }

  const auto ink = Color::rgba(0.f, .02f, .05f, util::saturate(m.shadowOpacity));
  const float radius = util::clamp(rounding, 0.f, util::min(rect.width, rect.height) * .5f);
  drawRoundedMesh(shadow, radius, ink, ink, 0.f, m.shadowBlur);
}

void Renderer::drawRect(const Rect& rect, const Color& fill, const Color& border, float rounding, float borderWidth) {
  drawRectFilled(rect, fill, rounding);
  if (borderWidth > 0.0f) {
    drawRectBorder(rect, border, borderWidth, rounding);
  }
}

void Renderer::drawLine(const Vec2& a, const Vec2& b, const Color& color, float thickness) {
  const std::array path{a, b};
  drawStroke(path, color, thickness);
}

void Renderer::drawStroke(std::span<const Vec2> path, const Color& color, float thickness) {
  const Rect clip = currentClipRect();
  if (thickness <= 0 || path.size() < 2 || clip.width <= 0 || clip.height <= 0) {
    return;
  }

  const float aa = pixelSize();
  const float outer = (thickness + aa) * .5f;
  const float core = util::max(0.f, (thickness - aa) * .5f);
  const auto ink = util::colorWithAlpha(color, color.a * util::saturate(thickness / aa)).toABGR32();
  const auto clear = util::colorWithAlpha(color, 0).toABGR32();
  const auto offset = static_cast<unsigned>(m_drawList.indices.size());
  const auto first = static_cast<unsigned>(m_drawList.vertices.size());
  for (std::size_t i = 0; i < path.size(); ++i) {
    const auto delta = path[util::min(i + 1, path.size() - 1)] - path[i ? i - 1 : 0];
    if (delta == Vec2{}) {
      continue;
    }

    auto normal = util::mul(Vec2{-delta.y, delta.x}, util::invLength(delta));
    if (i > 0 && i + 1 < path.size()) {
      // Intersect the offset edges so coverage stays constant through the join.
      const auto incoming = path[i] - path[i - 1];
      const auto outgoing = path[i + 1] - path[i];
      const auto a = util::mul(incoming, util::invLength(incoming));
      const auto b = util::mul(outgoing, util::invLength(outgoing));
      const float denominator = 1.f + util::dot(a, b);
      if (denominator >= .5f && incoming != Vec2{} && outgoing != Vec2{}) {
        normal = util::mul(Vec2{-a.y - b.y, a.x + b.x}, 1.f / denominator);
      }
    }

    const auto index = static_cast<unsigned>(m_drawList.vertices.size());
    for (const float d : {-outer, -core, core, outer}) {
      m_drawList.vertices.push_back({path[i] + util::mul(normal, d), {.5f, .5f}, util::abs(d) == outer ? clear : ink});
    }

    if (index > first) {
      joinSections(m_drawList, index - 4, index, 4);
    }
  }

  if (m_drawList.indices.size() > offset) {
    appendCommand({.indexOffset = offset, .indexCount = static_cast<unsigned>(m_drawList.indices.size()) - offset, .clipRect = clip, .textureHandle = m_whiteTexture->handle(), .effect = {}});
  }
}

void Renderer::drawBezier(const Vec2& start, const Vec2& control1, const Vec2& control2, const Vec2& end, const Color& color, float thickness) {
  const float bend = util::max(util::length(start + control2 - util::mul(control1, 2.f)), util::length(control1 + end - util::mul(control2, 2.f)));
  const int steps = static_cast<int>(util::clamp(std::ceil(std::sqrt(6 * bend / pixelSize())), 2.f, 1024.f));
  std::vector<Vec2> path;
  for (int i = 0; i <= steps; ++i) {
    path.push_back(cubicBezier(start, control1, control2, end, static_cast<float>(i) / static_cast<float>(steps)));
  }

  drawStroke(path, color, thickness);
}

void Renderer::drawHermite(const Vec2& start, const Vec2& tangentStart, const Vec2& end, const Vec2& tangentEnd, const Color& color, float thickness) {
  drawBezier(start, start + util::div(tangentStart, 3.f), end - util::div(tangentEnd, 3.f), end, color, thickness);
}

void Renderer::drawTitleBar(const Rect& bounds, float rounding, bool selected) {
  if (bounds.width <= 0 || bounds.height <= 0) {
    return;
  }

  const auto& palette = m_activeTheme.palette;
  const float strength = util::clamp(m_activeTheme.metrics.headerGradientStrength, 0.f, 1.f);
  // Clip the lower corners flush with the panel and keep the upper corners rounded.
  const Rect cap{bounds.x, bounds.y, bounds.width, bounds.height + rounding};
  pushClipRect(bounds);
  const Color fill = palette.titleBar.value_or(palette.systemColors ? palette.surface : selected ? util::colorLerp(palette.surfaceHover, palette.accent, .07f) : palette.surface);
  drawRectFilled(cap, fill, rounding);
  const Color rim = util::colorLerp(palette.border, palette.accent, .36f * strength);
  const Color edge = util::colorLerp(palette.border, palette.base, .42f * strength);
  const float line = util::max(pixelSize(), m_activeTheme.metrics.borderWidth);
  drawRectBorderGradient(cap, rim, edge, line, rounding);
  drawRectFilled({bounds.x, bounds.bottom() - line * 2, bounds.width, line}, util::colorLerp(fill, rim, .55f));
  drawRectFilled({bounds.x, bounds.bottom() - line, bounds.width, line}, edge);
  popClipRect();
}

void Renderer::drawImage(const Rect& bounds, const Image& image, float opacity) {
  drawImageRegion(bounds, image, {0, 0, 1, 1}, opacity);
}

Image Renderer::rasterizeAtlas(const Image& image, unsigned columns, unsigned rows, float logicalCellSize) const {
  if (!columns || !rows || !m_activeWindow || !(logicalCellSize > 0)) {
    return {};
  }

  if (!image.isScalable()) {
    return image;
  }

  const auto scale = m_activeWindow->displayMetrics().effectiveRenderScale();
  const auto pixels = std::ceil(logicalCellSize * util::max(scale.x, scale.y));
  if (!(pixels >= 1 && pixels * columns * rows * pixels <= 4096.f * 4096.f)) {
    return {};
  }

  const auto cell = static_cast<unsigned>(pixels);
  return image.rasterized(columns * cell, rows * cell);
}

bool Renderer::drawImageQuad(const std::array<Vertex2D, 4>& corners, const Image& image, BlendMode blend) {
  if (image.isScalable()) {
    return false;
  }

  // Negative U is reserved for encoded atlas patches in the UI shader.
  for (const auto& v : corners) {
    if (!std::isfinite(v.position.x) || !std::isfinite(v.position.y) || !(v.uv.x >= 0 && v.uv.x <= 1 && v.uv.y >= 0 && v.uv.y <= 1)) {
      return false;
    }
  }

  const auto clip = currentClipRect();
  const auto [left, right] = std::ranges::minmax_element(corners, {}, [](const auto& v) {
    return v.position.x;
  });

  const auto [top, bottom] = std::ranges::minmax_element(corners, {}, [](const auto& v) {
    return v.position.y;
  });

  if (clip.width <= 0 || clip.height <= 0 || left->position.x >= clip.right() || right->position.x <= clip.x || top->position.y >= clip.bottom() || bottom->position.y <= clip.y) {
    return true;
  }

  auto* texture = image.isNull() ? m_whiteTexture.get() : imageTexture(image);
  if (!texture) {
    return false;
  }

  const auto base = static_cast<uint32_t>(m_drawList.vertices.size());
  const auto offset = static_cast<uint32_t>(m_drawList.indices.size());
  m_drawList.vertices.insert(m_drawList.vertices.end(), corners.begin(), corners.end());
  m_drawList.indices.insert(m_drawList.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
  appendCommand({.indexOffset = offset, .indexCount = 6, .clipRect = clip, .textureHandle = texture->handle(), .blendMode = blend, .effect = image.effect(), .parameters = image.effectParameters()});
  return true;
}

void Renderer::drawImageRegion(const Rect& bounds, const Image& image, Rect source, float opacity) {
  if (!(source.x >= 0 && source.y >= 0 && source.width > 0 && source.height > 0 && source.right() <= 1.000001f && source.bottom() <= 1.000001f)) {
    return;
  }

  if (image.isNull() || opacity <= 0.f || bounds.width <= 0 || bounds.height <= 0 || !util::rectOverlaps(bounds, currentClipRect())) {
    return;
  }

  if (image.isScalable()) {
    const auto scale = m_activeWindow->displayMetrics().effectiveRenderScale();
    const auto w = std::ceil(bounds.width * scale.x / source.width);
    const auto h = std::ceil(bounds.height * scale.y / source.height);
    // Align the resolved SVG pixels to avoid a second filtering pass.
    // Preserve explicit sampling and atlas coordinates for pixel art and tiles.
    if (image.filter() == TextureFilter::Linear && source.width == 1 && source.height == 1 && w >= 1 && h >= 1 && w <= 256 && h <= 256) {
      const float width = util::max(1.f, std::round(bounds.width * scale.x));
      const float height = util::max(1.f, std::round(bounds.height * scale.y));
      const Rect target{std::round(bounds.x * scale.x) / scale.x, std::round(bounds.y * scale.y) / scale.y, width / scale.x, height / scale.y};
      drawImageRegion(target, image.rasterized(static_cast<unsigned>(width), static_cast<unsigned>(height)), source, opacity);
      return;
    }

    if (w > 0 && h > 0 && w * h <= 4096.f * 4096.f) {
      drawImageRegion(bounds, image.rasterized(static_cast<unsigned>(w), static_cast<unsigned>(h)), source, opacity);
    }

    return;
  }

  if (auto* texture = imageTexture(image)) {
    appendQuad(bounds, {.x = source.x, .y = source.y}, {.x = source.right(), .y = source.bottom()}, Color::rgba(1, 1, 1, util::saturate(opacity)), texture->handle(), image.effect(),
               image.effectParameters());
  }
}

Texture2D* Renderer::imageTexture(const Image& image) {
  auto it = std::ranges::find_if(m_images, [&](const ImageTexture& item) {
    // Image owns its pixel buffer directly. Comparing owners avoids a reference count change per tile.
    return item.filter == image.filter() && !item.pixels.owner_before(image.m_pixels) && !image.m_pixels.owner_before(item.pixels);
  });

  if (it == m_images.end()) {
    auto texture = m_device->createTexture({.width = image.width(), .height = image.height(), .filter = image.filter(), .debugName = "GlacierUI.Image"});
    if (!texture) {
      return nullptr;
    }

    texture->uploadRGBA8(std::as_bytes(std::span(*image.m_pixels)), image.width(), image.height());
    m_images.push_back({image.m_pixels, std::move(texture), image.filter()});
    it = std::prev(m_images.end());
  }

  // Keep repeated atlas draws one lookup away without extending the image lifetime.
  if (it != m_images.begin()) {
    std::iter_swap(m_images.begin(), it);
  }

  return m_images.front().texture.get();
}

bool Renderer::drawAtlasPatches(Rect bounds, const Image& image, int x, int y, int size, const std::array<std::array<int, 2>, 4>& patches) {
  const auto backend = m_device->backendType();
  if (backend != BackendType::OpenGL && backend != BackendType::Vulkan && backend != BackendType::Direct3D11 && backend != BackendType::Direct3D12) {
    return false;
  }

  if (image.isNull() || image.isScalable() || x < 0 || y < 0 || x > 32767 || y > 32767 || size <= 0 || size > 255) {
    return false;
  }

  // Six bits per source cell and eight for its side length. All vertices
  // carry the same data so the shader can select a quadrant per fragment.
  uint32_t packed = uint32_t(size) << 24;
  for (size_t i = 0; i < patches.size(); ++i) {
    const auto [column, row] = patches[i];
    if (column < 0 || column > 7 || row < 0 || row > 7 || x + (column + 1) * size > int(image.width()) || y + (row + 1) * size > int(image.height())) {
      return false;
    }

    packed |= uint32_t(column + row * 8) << (6 * i);
  }

  auto* texture = imageTexture(image);
  if (!texture) {
    return false;
  }

  // Ordinary UVs are nonnegative. A negative U identifies a patch quad.
  const Vec2 origin{float(-2 * x - 2), float(2 * y)};
  appendPackedQuad(bounds, origin, origin + Vec2{-1, 1}, packed, texture->handle());
  return true;
}

void Renderer::drawCheckmark(const Rect& box, const Color& color, float thickness) {
  const float side = util::min(box.width, box.height);
  if (side <= 0.0f) {
    return;
  }

  const Vec2 center = util::rectCenter(box);
  const Vec2 joint{center.x - side * 0.08f, center.y + side * 0.21f};
  drawLine({center.x - side * 0.29f, center.y}, joint, color, thickness);
  drawLine(joint, {center.x + side * 0.31f, center.y - side * 0.18f}, color, thickness);
}

Color Renderer::ensureReadableText(const Color& fg, const Color& bg, float minContrast) noexcept {
  if (util::colorContrastRatio(fg, bg) >= minContrast) {
    return fg;
  }

  const auto dark = Color::fromHex(0x0A141F, fg.a);
  const auto light = Color::fromHex(0xF8FCFF, fg.a);
  return util::colorContrastRatio(dark, bg) >= util::colorContrastRatio(light, bg) ? dark : light;
}

void Renderer::drawRun(const Vec2& pos, const ShapedRun& run, const Color& color, const FontDescriptor& font, const Rect* center) {
  if (run.glyphs.empty()) {
    return;
  }

  Color ink = color;
  if (m_activeTheme.metrics.autoTextContrast && !m_activeTheme.palette.systemColors) {
    const auto clip = currentClipRect();
    const auto point = util::rectClampPoint(clip, {pos.x + run.totalAdvance * .5f, pos.y + run.height * .5f});
    Color background = m_activeTheme.palette.windowBg;
    for (auto it = m_backgrounds.rbegin(); it != m_backgrounds.rend(); ++it) {
      if (it->first.contains(point)) {
        background = it->second;
        break;
      }
    }

    ink = ensureReadableText(color, background);
  }

  const float scale = 1.f / pixelSize();
  auto physical = font;
  physical.pointSize = util::clamp(font.pointSize * scale, 1.f, 256.f);
  // Cache device sizes on demand. At 2x each half pixel is a full sample.
  const float density = physical.supersample && physical.pointSize <= 128.f ? 2.f : 1.f;
  physical.pointSize = std::round(physical.pointSize * density) / density;
  // A bitmap texel must cover one physical pixel, including at fractional DPI.
  const float rasterScale = scale;
  Vec2 pen{pos.x, pos.y + run.ascent};
  if (center) {
    // Align the ink, including marks and descenders, using the same device
    // glyphs as the draw pass. Advance widths include invisible side bearings.
    Vec2 cursor{};
    Rect inkBounds{};
    bool found = false;
    for (const auto& glyph : run.glyphs) {
      const auto& entry = m_atlas->lookup(glyph, physical);
      if (entry.handle) {
        const auto& bitmap = entry.bounds;
        const Rect box{cursor.x + glyph.xOffset + bitmap.x / scale, cursor.y - glyph.yOffset + bitmap.y / scale, bitmap.width / scale, bitmap.height / scale};
        if (found) {
          const float left = util::min(box.x, inkBounds.x);
          const float top = util::min(box.y, inkBounds.y);
          inkBounds = {left, top, util::max(box.right(), inkBounds.right()) - left, util::max(box.bottom(), inkBounds.bottom()) - top};
        } else {
          inkBounds = box;
          found = true;
        }
      }

      cursor.x += glyph.xAdvance;
      cursor.y -= glyph.yAdvance;
    }

    if (!found) {
      return;
    }

    const auto target = util::rectCenter(*center);
    const auto origin = util::rectCenter(inkBounds);
    if (inkBounds.width <= center->width) {
      pen.x = target.x - origin.x;
    }

    pen.y = target.y - origin.y;
  }

  auto glyphs = std::span(run.glyphs);
  FontAtlas::VisibleRange* range = nullptr;
  FontAtlas::InkLimits* measure = nullptr;
  const FontAtlas::InkLimits* limits = nullptr;
  const auto clip = currentClipRect();
  if (!m_atlas->lines.empty() && &m_atlas->lines.front().run == &run) {
    auto& line = m_atlas->lines.front();
    // A selection repaints part of the same line. The quad check below still clips individual glyphs.
    const auto hit = std::ranges::find_if(line.ranges, [&](const auto& item) {
      return item.scale == scale && item.origin == pen && util::rectContainsRect(item.clip, clip);
    });

    if (hit != line.ranges.end()) {
      pen = hit->start;
      glyphs = glyphs.subspan(hit->first, hit->end - hit->first);
    } else {
      std::swap(line.ranges.front(), line.ranges.back());
      range = &line.ranges.front();
      *range = {.origin = pen, .clip = clip, .scale = scale};
      if (line.limits.scale == scale) {
        limits = &line.limits;
      } else {
        line.limits = {.scale = scale};
        measure = &line.limits;
      }
    }
  }

  for (const auto& glyph : glyphs) {
    const auto origin = pen;
    pen.x += glyph.xAdvance;
    pen.y -= glyph.yAdvance;
    if (measure != nullptr) {
      measure->minOffset = util::min(measure->minOffset, glyph.xOffset);
      measure->forward = measure->forward && glyph.xAdvance >= 0.F;
    } else if (limits != nullptr && limits->outside(origin.x + glyph.xOffset, clip)) {
      if (origin.x >= clip.right() && limits->pastEnd(origin.x, clip)) {
        break;
      }

      continue;
    }

    const auto& entry = m_atlas->lookup(glyph, physical);
    if (entry.handle != 0) {
      if (measure != nullptr) {
        measure->include(entry.bounds);
      }

      Rect quad = entry.bounds;
      quad.x = std::round((origin.x + glyph.xOffset + quad.x / rasterScale) * scale) / scale;
      quad.y = std::round((origin.y - glyph.yOffset + quad.y / rasterScale) * scale) / scale;
      quad.width /= rasterScale;
      quad.height /= rasterScale;
      // Record actual ink bounds, including overhangs and non-monotone advances.
      if (util::rectOverlaps(quad, clip)) {
        if (range != nullptr) {
          const auto index = static_cast<size_t>(&glyph - glyphs.data());
          if (range->end == 0) {
            range->first = index;
            range->start = origin;
          }

          range->end = index + 1;
        }

        appendQuad(quad, entry.uv0, entry.uv1, ink, entry.handle);
      }
    }
  }
}

void Renderer::drawCenteredText(const Rect& bounds, std::string_view text, const Color& color) {
  auto& fonts = FontManager::current();
  const auto run = fonts.shape(text);
  const Vec2 origin{bounds.x + util::max(0.f, (bounds.width - run.totalAdvance) * .5f), bounds.y + (bounds.height - run.height) * .5f};
  drawRun(origin, run, color, fonts.defaultFont(), &bounds);
}

void Renderer::drawText(const Vec2& pos, std::string_view text, const Color& color) {
  const auto& fonts = FontManager::current();
  const auto clip = currentClipRect();
  if (!m_atlas || clip.width <= 0 || clip.height <= 0) {
    return;
  }

  ShapedRun temporary;
  const auto& run = m_atlas->defaultRun(text, fonts, temporary);
  drawRun(pos, run, color, fonts.defaultFont());
}

void Renderer::drawText(const Vec2& pos, std::string_view text, const Color& color, const FontDescriptor& font, const ShapingOptions& options) {
  drawRun(pos, FontManager::current().shape(text, font, options), color, font);
}

Size Renderer::measureText(std::string_view text) const {
  if (!m_atlas) {
    return measureDefaultText(text);
  }

  ShapedRun temporary;
  const auto& run = m_atlas->defaultRun(text, FontManager::current(), temporary);
  return {run.totalAdvance, run.height};
}

Size Renderer::measureText(std::string_view text, const FontDescriptor& font, const ShapingOptions& options) const {
  const auto run = FontManager::current().shape(text, font, options);
  return {run.totalAdvance, run.height};
}

} // namespace glacier::render
