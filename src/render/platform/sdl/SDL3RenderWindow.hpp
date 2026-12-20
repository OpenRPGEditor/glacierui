#pragma once
#include "../../backends/sdl/SDL3SharedState.hpp"
#include "SdlCursor.hpp"
#include "SdlIcon.hpp"
#include "SdlMoveRegion.hpp"

namespace glacier::render::sdl {
class SDL3RenderWindow final : public RenderWindow {
public:
  SDL3RenderWindow(SDL3SharedState& state, SDL_Window* window, SDL_Renderer* renderer, const RenderWindowDesc& desc, bool ownsNative)
  : m_state(state)
  , m_window(window)
  , m_renderer(renderer)
  , m_ownsNative(ownsNative)
  , m_title(desc.title)
  , m_platform(detectSDLPlatform())
  , m_hiDpiMode(desc.hiDpiMode)
  , m_userScale(desc.userScale) {
    if (m_window) {
      m_windowId = SDL_GetWindowID(m_window);
      if (!desc.popupMenu) {
        SDL_SetWindowTitle(m_window, m_title.c_str());
        SDL_SetWindowSize(m_window, static_cast<int>(desc.width), static_cast<int>(desc.height));
      }

      if (desc.hasPosition && !desc.popupMenu) {
        SDL_SetWindowPosition(m_window, desc.x, desc.y);
      }

      if (!desc.popupMenu) {
        SDL_StartTextInput(m_window);
      }

      m_state.windowsById[m_windowId] = this;
    }

    if (m_renderer) {
      if (const char* name = SDL_GetRendererName(m_renderer)) {
        m_driverName = name;
      }

      SDL_SetRenderDrawBlendMode(m_renderer, SDL_BLENDMODE_BLEND);
      SDL_SetRenderVSync(m_renderer, desc.vsync ? 1 : 0);
    }

    refreshMetrics();
  }

  SdlCursor m_pointer;

  void applyCursor(Cursor::Shape shape) override {
    m_pointer.apply(m_window, shape);
  }

  ~SDL3RenderWindow() override {
    m_pointer.release();
    m_moveRegion.update(m_window, {});
    if (m_windowId != 0) {
      m_state.windowsById.erase(m_windowId);
      m_state.eventQueues.erase(m_windowId);
    }

    if (m_layer) {
      SDL_DestroyTexture(m_layer);
    }

    if (m_offscreenTarget) {
      SDL_SetRenderTarget(m_renderer, nullptr);
      SDL_DestroyTexture(m_offscreenTarget);
    }

    if (m_ownsNative) {
      if (m_renderer) {
        m_state.unregisterRenderer(m_renderer);
        if (m_state.activeRenderer == m_renderer) {
          m_state.activeRenderer = m_state.renderer;
        }

        SDL_DestroyRenderer(m_renderer);
        m_renderer = nullptr;
      }

      if (m_window) {
        SDL_DestroyWindow(m_window);
        m_window = nullptr;
      }
    }
  }

  std::uint32_t width() const noexcept override {
    return m_metrics.logicalWidth;
  }

  std::uint32_t height() const noexcept override {
    return m_metrics.logicalHeight;
  }

  float dpiScale() const noexcept override {
    return m_metrics.effectiveContentScale();
  }

  const DisplayMetrics& displayMetrics() const noexcept override {
    return m_metrics;
  }

  void setHiDpiMode(HiDpiMode mode) override {
    m_hiDpiMode = mode;
    refreshMetrics();
    applyRenderScale();
  }

  float userScale() const noexcept override {
    return m_metrics.userScale;
  }

  void setUserScale(float scale) override {
    m_userScale = util::clamp((scale > 0.0f) ? scale : 1.0f, 0.25f, 8.0f);
    refreshMetrics();
    applyRenderScale();
  }

  std::string_view title() const noexcept override {
    return m_title;
  }

  bool isAltPressed() const noexcept override {
    return m_window && SDL_GetKeyboardFocus() == m_window && (SDL_GetModState() & SDL_KMOD_ALT);
  }

  bool isOpen() const noexcept override {
    return m_open;
  }

  bool isNativeWindow() const noexcept override {
    return m_window != nullptr && m_renderer != nullptr;
  }

  std::string_view graphicsDriverName() const noexcept override {
    return m_driverName;
  }

  void setVisible(bool visible) override {
    if (m_window && visible != m_visible) {
      if (visible) {
        SDL_ShowWindow(m_window);
      } else {
        SDL_HideWindow(m_window);
      }

      m_visible = visible;
    }
  }

  bool applyIcon(const Image& icon) override {
    return setSdlIcon(m_window, icon);
  }

  void setTitle(std::string title) override {
    m_title = std::move(title);
    if (m_window) {
      SDL_SetWindowTitle(m_window, m_title.c_str());
    }
  }

  void resize(std::uint32_t width, std::uint32_t height) override {
    if (m_window) {
      SDL_SetWindowSize(m_window, static_cast<int>(width), static_cast<int>(height));
    }

    refreshMetrics();
  }

  void setNativeMoveRegion(Rect region) override {
    m_moveRegion.update(m_window, region);
  }

  void setBordered(bool bordered) override {
    if (m_window) {
      SDL_SetWindowBordered(m_window, bordered);
    }
  }

  bool isBordered() const noexcept override {
    return m_window && !(SDL_GetWindowFlags(m_window) & SDL_WINDOW_BORDERLESS);
  }

  Vec2 position() const noexcept override {
    int x = 0;
    int y = 0;
    if (m_window) {
      SDL_GetWindowPosition(m_window, &x, &y);
    }

    return {static_cast<float>(x), static_cast<float>(y)};
  }

  void setPosition(int x, int y) override {
    if (m_window) {
      SDL_SetWindowPosition(m_window, x, y);
    }
  }

  std::uint32_t parentWindowId() const noexcept override {
    auto* parent = SDL_GetWindowParent(m_window);
    return parent ? SDL_GetWindowID(parent) : 0;
  }

  std::uint32_t nativeWindowId() const noexcept override {
    return m_windowId;
  }

  void syncMetricsFromEvent() {
    refreshMetrics();
  }

  void deferCloseRequests(bool enabled) override {
    m_deferClose = enabled;
  }

  void markClosedFromEvent() {
    if (!m_deferClose) {
      m_open = false;
    }
  }

  Vec2 windowToRenderCoords(float wx, float wy) const noexcept {
    const Vec2 fb = m_metrics.framebufferScale();
    const Vec2 rs = m_metrics.effectiveRenderScale();
    const float sx = (rs.x > 0.0f) ? (fb.x / rs.x) : 1.0f;
    const float sy = (rs.y > 0.0f) ? (fb.y / rs.y) : 1.0f;
    return {wx * sx, wy * sy};
  }

  bool pollEvent(InputEvent& outEvent) override {
    m_state.pumpEvents();
    const auto it = m_state.eventQueues.find(m_windowId);
    if (it == m_state.eventQueues.end() || it->second.empty()) {
      return false;
    }

    outEvent = std::move(it->second.front());
    it->second.pop_front();
    return true;
  }

  void beginPass(const Color& clearColor) override {
    if (!m_renderer) {
      return;
    }

    m_state.activeRenderer = m_renderer;
    // SDL's offscreen GL pbuffer keeps its initial extent after window resizing.
    // A render target gives readback the same dimensions as the logical viewport.
    if (m_platform == PlatformKind::Headless && m_driverName == "opengl") {
      if (!m_offscreenTarget || m_targetWidth != m_metrics.pixelWidth || m_targetHeight != m_metrics.pixelHeight) {
        SDL_SetRenderTarget(m_renderer, nullptr);
        if (m_offscreenTarget) {
          SDL_DestroyTexture(m_offscreenTarget);
        }

        m_targetWidth = m_metrics.pixelWidth;
        m_targetHeight = m_metrics.pixelHeight;
        m_offscreenTarget = SDL_CreateTexture(m_renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, static_cast<int>(m_targetWidth), static_cast<int>(m_targetHeight));
      }

      SDL_SetRenderTarget(m_renderer, m_offscreenTarget);
    }

    applyRenderScale();
    SDL_SetRenderDrawColorFloat(m_renderer, clearColor.r, clearColor.g, clearColor.b, clearColor.a);
    SDL_RenderClear(m_renderer);
  }

  bool beginLayer() override {
    const int w = static_cast<int>(m_metrics.pixelWidth);
    const int h = static_cast<int>(m_metrics.pixelHeight);
    if (m_layer && (m_layer->w != w || m_layer->h != h)) {
      SDL_DestroyTexture(m_layer);
      m_layer = nullptr;
    }

    if (!m_layer) {
      m_layer = SDL_CreateTexture(m_renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, w, h);
    }

    if (!m_layer || !SDL_SetRenderTarget(m_renderer, m_layer)) {
      return false;
    }

    m_layerUsed = true;
    applyRenderScale();
    SDL_SetRenderDrawColor(m_renderer, 0, 0, 0, 0);
    SDL_RenderClear(m_renderer);
    return true;
  }

  void endLayer(float opacity) override {
    SDL_SetRenderTarget(m_renderer, m_offscreenTarget);
    SDL_SetRenderClipRect(m_renderer, nullptr);
    SDL_SetRenderScale(m_renderer, 1.f, 1.f);
    SDL_SetTextureBlendMode(m_layer, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
    SDL_SetTextureColorModFloat(m_layer, opacity, opacity, opacity);
    SDL_SetTextureAlphaModFloat(m_layer, opacity);
    SDL_RenderTexture(m_renderer, m_layer, nullptr, nullptr);
    applyRenderScale();
  }

  void endPass() override {
    if (!m_layerUsed && m_layer) {
      SDL_DestroyTexture(m_layer);
      m_layer = nullptr;
    }

    m_layerUsed = false;
    if (m_renderer) {
      SDL_SetRenderClipRect(m_renderer, nullptr);
    }
  }

  bool setVSync(bool enabled) override {
    return m_renderer && SDL_SetRenderVSync(m_renderer, enabled ? 1 : 0);
  }

  void present() override {
    if (m_renderer) {
      if (m_offscreenTarget) {
        SDL_SetRenderTarget(m_renderer, nullptr);
      }

      SDL_RenderPresent(m_renderer);
    }
  }

  void close() override {
    m_open = false;
  }

  bool readPixelsRGBA8(std::vector<std::uint8_t>& outPixels, std::uint32_t& outWidth, std::uint32_t& outHeight) const override {
    outPixels.clear();
    outWidth = 0;
    outHeight = 0;
    if (!m_renderer) {
      return false;
    }

    SDL_Surface* raw = SDL_RenderReadPixels(m_renderer, nullptr);
    if (!raw) {
      return false;
    }

    SDL_Surface* rgba = (raw->format == SDL_PIXELFORMAT_RGBA32) ? raw : SDL_ConvertSurface(raw, SDL_PIXELFORMAT_RGBA32);
    if (!rgba) {
      SDL_DestroySurface(raw);
      return false;
    }

    outWidth = static_cast<std::uint32_t>(rgba->w);
    outHeight = static_cast<std::uint32_t>(rgba->h);
    const std::size_t rowBytes = static_cast<std::size_t>(rgba->w) * 4u;
    outPixels.resize(rowBytes * static_cast<std::size_t>(rgba->h));
    for (int y = 0; y < rgba->h; ++y) {
      const auto* src = static_cast<const std::uint8_t*>(rgba->pixels) + static_cast<std::size_t>(y) * static_cast<std::size_t>(rgba->pitch);
      std::memcpy(outPixels.data() + static_cast<std::size_t>(y) * rowBytes, src, rowBytes);
    }

    if (rgba != raw) {
      SDL_DestroySurface(rgba);
    }

    SDL_DestroySurface(raw);
    return true;
  }

private:
  void refreshMetrics() {
    int logW = 1280;
    int logH = 720;
    int pixW = 1280;
    int pixH = 720;
    float density = 1.0f;
    float scale = 1.0f;
    if (m_window) {
      SDL_GetWindowSize(m_window, &logW, &logH);
      SDL_GetWindowSizeInPixels(m_window, &pixW, &pixH);
      density = SDL_GetWindowPixelDensity(m_window);
      scale = SDL_GetWindowDisplayScale(m_window);
    }

    m_metrics = DisplayMetrics::computeFromPlatform(static_cast<std::uint32_t>(util::max(1, logW)), static_cast<std::uint32_t>(util::max(1, logH)), static_cast<std::uint32_t>(util::max(1, pixW)),
                                                    static_cast<std::uint32_t>(util::max(1, pixH)), density, scale, m_platform, m_hiDpiMode, m_userScale);
  }

  void applyRenderScale() {
    if (!m_renderer) {
      return;
    }

    const Vec2 rs = m_metrics.effectiveRenderScale();
    SDL_SetRenderScale(m_renderer, rs.x, rs.y);
  }

  SDL3SharedState& m_state;
  SDL_Window* m_window = nullptr;
  SDL_Renderer* m_renderer = nullptr;
  bool m_ownsNative = false;
  std::uint32_t m_windowId = 0;
  std::string m_title;
  std::string m_driverName = "sdl3";
  PlatformKind m_platform = PlatformKind::Unknown;
  SdlMoveRegion m_moveRegion;
  HiDpiMode m_hiDpiMode = HiDpiMode::Auto;
  float m_userScale = 1.0f;
  DisplayMetrics m_metrics{};
  bool m_open = true;
  bool m_deferClose = false;
  bool m_visible = true;
  SDL_Texture* m_layer = nullptr;
  bool m_layerUsed = false;
  SDL_Texture* m_offscreenTarget = nullptr;
  unsigned m_targetWidth = 0;
  unsigned m_targetHeight = 0;
};

} // namespace glacier::render::sdl
