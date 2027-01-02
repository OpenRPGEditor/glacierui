#include "Native.hpp"
#include "glacier/render/FrameReadback.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "render/FramePresenterPriv.hpp"
#include "render/platform/Surface.hpp"
#include "render/PopupOwnerPriv.hpp"
#include <cstdint>
#include <memory>
#include <span>
#include <utility>
#include <vector>

namespace glacier::render {
namespace {
struct Window final : RenderWindow, detail::PopupHost {
  RenderWindowDesc desc;
  std::shared_ptr<Reference> identity = std::make_shared<Reference>(this);
  Handle popupOwner;
  // Destroy the popup's graphics and surface before releasing the native
  // owner. SDL destroys owned windows when their parent is destroyed.
  std::shared_ptr<Surface> ownerSurface;
  std::shared_ptr<Surface> surface;
  std::unique_ptr<Graphics> gpu;
  DisplayMetrics metrics;
  Frame frame;
  std::unique_ptr<detail::FramePresenter> presenter;

  void waitForPresentation() const {
    if (presenter) {
      presenter->wait();
    }
  }

  Window*& active;
  Window*& root;
  unsigned parent;
  bool open = true;

  Window(const RendererConfig& cfg, const RenderWindowDesc& options, Window*& current, Window*& main, Window* owner)
  : desc(options)
  , popupOwner(track(options.popupMenu ? owner : nullptr))
  , ownerSurface(options.popupMenu && owner != nullptr ? owner->surface : nullptr)
  , surface(createSurface(cfg, options, owner != nullptr ? owner->surface.get() : nullptr))
  , active(current)
  , root(main)
  , parent(owner != nullptr ? owner->nativeWindowId() : 0) {
    if (!surface) {
      m_diagnostics.error("Unsupported window provider");
      return;
    }

    if (!surface->error.empty()) {
      m_diagnostics.error("{}", surface->error);
      return;
    }

    switch (cfg.backend) {
#ifdef GLACIER_HAVE_OPENGL
    case BackendType::OpenGL:
      gpu = createGL(*surface);
      break;
#endif
#ifdef GLACIER_HAVE_VULKAN
    case BackendType::Vulkan:
      gpu = createVulkan(*surface);
      if (gpu && gpu->error.empty()) {
        gpu->setVSync(options.vsync);
      }

      break;
#endif
#ifdef _WIN32
    case BackendType::Direct3D11:
    case BackendType::Direct3D12:
      gpu = createDX(*surface, cfg.backend == BackendType::Direct3D12, options.vsync);
      break;
#endif
    default:
      m_diagnostics.error("Unsupported graphics API");
      return;
    }

    if (!gpu) {
      m_diagnostics.error("Graphics backend unavailable");
      return;
    }

    if (!healthy()) {
      return;
    }

    driver = backendTypeName(cfg.backend);
    refresh();
    if (!main) {
      main = this;
    }
  }

  Window(const Window&) = delete;
  Window(Window&&) = delete;
  Window& operator=(const Window&) = delete;
  Window& operator=(Window&&) = delete;

  [[nodiscard]] Handle reference() const override {
    return identity;
  }

  [[nodiscard]] Handle opener() const override {
    return popupOwner;
  }

  bool healthy() const {
    if (m_diagnostics.hasErrors()) {
      return false;
    }

    if (!surface->error.empty()) {
      m_diagnostics.error("{}", surface->error);
    } else if (!gpu->error.empty()) {
      m_diagnostics.error("{}", gpu->error);
    }

    return !m_diagnostics.hasErrors();
  }

  std::string_view driver;

  ~Window() {
    if (active == this) {
      active = nullptr;
    }

    if (root == this) {
      root = nullptr;
    }
  }

  void refresh() {
    const auto next = surface->metrics();
    if (next.pixelWidth != metrics.pixelWidth || next.pixelHeight != metrics.pixelHeight) {
      waitForPresentation();
      gpu->invalidateCapture();
    }

    metrics = next;
    metrics.userScale = desc.userScale;
    metrics.mode = desc.hiDpiMode;
  }

  uint32_t width() const noexcept override {
    return metrics.logicalWidth;
  }

  uint32_t height() const noexcept override {
    return metrics.logicalHeight;
  }

  float dpiScale() const noexcept override {
    return metrics.effectiveContentScale();
  }

  const DisplayMetrics& displayMetrics() const noexcept override {
    return metrics;
  }

  void setHiDpiMode(HiDpiMode v) override {
    desc.hiDpiMode = metrics.mode = v;
  }

  void setUserScale(float v) override {
    desc.userScale = metrics.userScale = util::clamp(v, .25f, 8.f);
  }

  std::string_view title() const noexcept override {
    return desc.title;
  }

  bool isAltPressed() const noexcept override {
    return surface->isAltPressed();
  }

  bool isOpen() const noexcept override {
    return open && !m_diagnostics.hasErrors() && (!ownerSurface || resolve(popupOwner) != nullptr);
  }

  bool isNativeWindow() const noexcept override {
    return true;
  }

  std::string_view graphicsDriverName() const noexcept override {
    return driver;
  }

  void applyCursor(Cursor::Shape shape) override {
    surface->applyCursor(shape);
  }

  void setVisible(bool v) override {
    surface->show(v);
  }

  void requestFocus() override {
    if (isOpen()) {
      surface->requestFocus();
    }
  }

  void setNativeMoveRegion(Rect region) override {
    surface->setMoveRegion(region);
  }

  void setBordered(bool v) override {
    surface->border(desc.bordered = v);
  }

  bool isBordered() const noexcept override {
    return desc.bordered;
  }

  bool applyIcon(const Image& icon) override {
    return surface->setIcon(icon);
  }

  void setTitle(std::string v) override {
    surface->title(v.c_str());
    desc.title = std::move(v);
  }

  void resize(unsigned w, unsigned h) override {
    surface->resize(w, h);
    refresh();
  }

  Vec2 position() const noexcept override {
    return surface->position();
  }

  void setPosition(int x, int y) override {
    surface->position(x, y);
  }

  unsigned parentWindowId() const noexcept override {
    return parent;
  }

  unsigned nativeWindowId() const noexcept override {
    return surface->id;
  }

  bool pollEvent(InputEvent& e) override {
    auto& q = surface->events;
    if (q.empty()) {
      surface->pump();
    }

    if (q.empty()) {
      return false;
    }

    e = std::move(q.front());
    q.pop_front();
    e.windowId = surface->id;
    if (e.type == InputEventType::MouseMove || e.type == InputEventType::MouseDown || e.type == InputEventType::MouseUp) {
      auto s = metrics.effectiveRenderScale();
      auto b = metrics.framebufferScale();
      e.x *= b.x / s.x;
      e.y *= b.y / s.y;
    }

    if (e.type == InputEventType::Resize || e.type == InputEventType::DpiChanged) {
      refresh();
      e.width = width();
      e.height = height();
      e.displayScale = metrics.displayScale;
      e.pixelDensity = metrics.pixelDensity;
    }

    return true;
  }

  void beginPass(const Color& c) override {
    if (!isOpen()) {
      return;
    }

    waitForPresentation();
    refresh();
    active = this;
    frame.clear = c;
    frame.vertices.clear();
    frame.batches.clear();
    frame.indices = {};
    frame.used = 1;
    frame.rangeCount = 0;
    frame.textures.clear();
  }

  void endPass() override {
    if (active != this) {
      return;
    }

    active = nullptr;
    if (!isOpen() || !metrics.pixelWidth || !metrics.pixelHeight) {
      return;
    }

    frame.ranges.resize(frame.rangeCount);
    frame.pixels.resize(frame.used);
    gpu->render(frame, metrics.pixelWidth, metrics.pixelHeight);
    healthy();
  }

  bool setVSync(bool enabled) override {
    if (!isOpen()) {
      return false;
    }

    waitForPresentation();
    const bool result = gpu->setVSync(enabled);
    return healthy() && result;
  }

  void present() override {
    if (isOpen()) {
      waitForPresentation();
      gpu->present();
      healthy();
    }
  }

  void close() override {
    open = false;
    waitForPresentation();
    surface->show(false);
  }

  bool readPixelsRGBA8(std::vector<uint8_t>& p, unsigned& w, unsigned& h) const override {
    w = metrics.pixelWidth;
    h = metrics.pixelHeight;
    if (!isOpen()) {
      return false;
    }

    waitForPresentation();
    const bool result = gpu->read(p);
    return healthy() && result;
  }
};

struct Device final : RenderDevice {
  RendererConfig config;
  Window* active = nullptr;
  Window* root = nullptr;
  RenderStats counters;
  uint64_t next = 1;

  explicit Device(const RendererConfig& c)
  : config(c) {}

  BackendType backendType() const noexcept override {
    return config.backend;
  }

  std::string_view backendName() const noexcept override {
    return backendTypeName(config.backend);
  }

  std::unique_ptr<RenderWindow> createWindow(const RenderWindowDesc& d) override {
    auto* owner = d.popupMenu ? dynamic_cast<Window*>(detail::PopupScope::current(*this)) : nullptr;
    auto window = std::make_unique<Window>(config, d, active, root, owner != nullptr ? owner : root);
    if (window->diagnostics().hasErrors()) {
      m_diagnostics.error("{} window creation failed: {}", backendName(), window->lastError());
      return {};
    }

    return window;
  }

  std::unique_ptr<GpuBuffer> createBuffer(const BufferDesc& d) override {
    return StagedBuffer::create(next++, d, counters, m_diagnostics);
  }

  std::unique_ptr<Texture2D> createTexture(const TextureDesc& d) override {
    return std::make_unique<StagedTexture2D>(next++, d);
  }

  std::unique_ptr<RenderPipeline> createPipeline(const PipelineDesc& d) override {
    return std::make_unique<StagedPipeline>(next++, d);
  }

  std::unique_ptr<ShaderProgram> createShaderProgram(const ShaderProgramDesc& d) override {
    return std::make_unique<StagedShaderProgram>(next++, d, backendType());
  }

  const RenderStats& stats() const noexcept override {
    return counters;
  }

  void resetStats() noexcept override {
    counters = {};
  }

  void drawIndexed(RenderPipeline&, GpuBuffer& vb, GpuBuffer& ib, Texture2D* tex, const DrawCommand& cmd) override {
    if (!active || !cmd.indexCount) {
      return;
    }

    auto& f = active->frame;
    auto& m = active->metrics;
    if (!m.pixelWidth || !m.pixelHeight) {
      return;
    }

    auto scale = m.effectiveRenderScale();
    if (f.vertices.empty()) {
      auto* vertices = dynamic_cast<StagedBuffer*>(&vb);
      auto* indices = dynamic_cast<StagedBuffer*>(&ib);
      if (!vertices || !indices) {
        m_diagnostics.error("Invalid native buffers");
        return;
      }

      auto bytes = vertices->data();
      f.vertices.resize(bytes.size() / sizeof(Vertex2D));
      memcpy(f.vertices.data(), bytes.data(), f.vertices.size() * sizeof(Vertex2D));
      f.indices = indices->data();
      for (auto& v : f.vertices) {
        v.position.x = v.position.x * 2 * scale.x / m.pixelWidth - 1;
        v.position.y = 1 - v.position.y * 2 * scale.y / m.pixelHeight;
      }

      counters.vertexCount = unsigned(f.vertices.size());
    }

    const auto indices = f.indices.size() / sizeof(uint32_t);
    if (f.vertices.empty() || cmd.indexOffset > indices || cmd.indexCount > indices - cmd.indexOffset) {
      m_diagnostics.error("Invalid index range");
      return;
    }

    auto r = cmd.clipRect;
    int x = util::max(0, int(r.x * scale.x));
    int y = util::max(0, int(r.y * scale.y));
    int w = util::min(int(m.pixelWidth), int(ceil((r.x + r.width) * scale.x))) - x;
    int h = util::min(int(m.pixelHeight), int(ceil((r.y + r.height) * scale.y))) - y;
    if (w <= 0 || h <= 0) {
      return;
    }

    auto* texture = dynamic_cast<StagedTexture2D*>(tex);
    if (tex && !texture) {
      m_diagnostics.error("Invalid native texture");
      return;
    }

    auto [slot, inserted] = f.textures.try_emplace(texture);
    if (inserted) {
      TextureInfo info{0, 1, 1, 0};
      if (texture && !texture->pixels.empty()) {
        info = {int(f.used), int(texture->width()), int(texture->height()), int(texture->filter == TextureFilter::Linear)};
        const Frame::Range range{texture->handle(), texture->revision, f.used};
        f.used += texture->pixels.size() / 4;
        if (f.rangeCount == f.ranges.size() || f.ranges[f.rangeCount] != range) {
          f.ranges.resize(f.rangeCount + 1);
          f.ranges[f.rangeCount] = range;
          if (f.used > f.pixels.size()) {
            f.pixels.resize(f.used);
          }

          memcpy(f.pixels.data() + range.offset, texture->pixels.data(), texture->pixels.size());
          ++f.pixelRevision;
        }

        ++f.rangeCount;
      }

      slot->second = info;
    }

    auto effect = cmd.effect;
    if (effect && effect->backend() != backendType()) {
      effect->setError("Image effect belongs to another renderer");
      effect.reset();
    }

    auto info = slot->second;
    info.parameters = cmd.parameters;
    f.batches.push_back({.x = x, .y = y, .w = w, .h = h, .first = cmd.indexOffset, .count = cmd.indexCount, .texture = info, .blend = cmd.blendMode, .effect = std::move(effect)});
    ++counters.drawCalls;
    counters.indexCount += cmd.indexCount;
  }
};
} // namespace

#ifdef GLACIER_HAVE_VULKAN
bool presentationPending(const RenderWindow& target) {
  const auto* window = dynamic_cast<const Window*>(&target);
  return window != nullptr && window->presenter && window->presenter->pending();
}

bool submitPresentation(RenderWindow& target) {
  auto* window = dynamic_cast<Window*>(&target);
  if (window == nullptr || window->active != window || presentationPending(target) || window->root != window || window->driver != backendTypeName(BackendType::Vulkan)) {
    return false;
  }

  window->active = nullptr;
  if (!window->isOpen() || !window->healthy()) {
    return true;
  }

  const auto& metrics = window->metrics;
  if (metrics.pixelWidth != 0 && metrics.pixelHeight != 0) {
    if (!window->presenter) {
      window->presenter = std::make_unique<detail::FramePresenter>(*window->gpu, window->frame);
    }

    auto& frame = window->frame;
    frame.ranges.resize(frame.rangeCount);
    frame.pixels.resize(frame.used);
    window->presenter->submit(metrics.pixelWidth, metrics.pixelHeight);
  }

  return true;
}
#endif

bool setFrameReadback(RenderWindow& window, FrameReadback policy) {
  auto* native = dynamic_cast<Window*>(&window);
  if (native == nullptr || !native->isOpen()) {
    return false;
  }

  native->waitForPresentation();
  return native->gpu->setFrameReadback(policy);
}

bool updateFrameCapture(RenderWindow& window, std::span<const PixelRegion> regions) {
  auto* native = dynamic_cast<Window*>(&window);
  if (native == nullptr || !native->isOpen()) {
    return false;
  }

  native->waitForPresentation();
  const bool captured = native->gpu->updateFrameCapture(regions);
  return native->healthy() && captured;
}

bool readLastCaptureRGBA8(const RenderWindow& window, std::vector<std::uint8_t>& pixels, std::uint32_t& width, std::uint32_t& height) {
  const auto* native = dynamic_cast<const Window*>(&window);
  if (native == nullptr || !native->isOpen()) {
    return false;
  }

  native->waitForPresentation();
  const bool copied = native->gpu->readLastCapture(pixels);
  if (!native->healthy() || !copied) {
    return false;
  }

  width = native->metrics.pixelWidth;
  height = native->metrics.pixelHeight;
  return true;
}

std::unique_ptr<RenderDevice> createNativeDevice(const RendererConfig& cfg) {
  return std::make_unique<Device>(cfg);
}
} // namespace glacier::render
