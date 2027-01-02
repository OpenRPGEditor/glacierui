#pragma once

#include "glacier/core/Image.hpp"

#include "glacier/core/Font.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Transition.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/RenderDevice.hpp"
#include "glacier/render/RenderTypes.hpp"
#include <cstdint>

#include <array>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

namespace glacier::render {

// High-level modular 2D UI renderer. Owns independent GPU primitives created via
// the configured RenderDevice and emits textured & solid geometry purely through
// custom DrawLists (including paged glyph atlases).
class Renderer {
public:
  explicit Renderer(const RendererConfig& config = {});
  explicit Renderer(std::unique_ptr<RenderDevice> device, const RendererConfig& config = {});
  ~Renderer();

  // Failed initialization leaves a closed headless window so existing
  // reference accessors are safe. Explicitly requesting Null is valid.
  [[nodiscard]] bool isValid() const noexcept {
    return !diagnostics().hasErrors();
  }

  [[nodiscard]] const DiagnosticBag& diagnostics() const noexcept {
    return m_diagnostics.hasErrors() ? m_diagnostics : m_window->diagnostics();
  }

  [[nodiscard]] const std::string& lastError() const noexcept {
    return diagnostics().lastError();
  }

  [[nodiscard]] RenderDevice& device() noexcept {
    return *m_device;
  }

  [[nodiscard]] const RenderDevice& device() const noexcept {
    return *m_device;
  }

  void requestCursor(Cursor::Shape shape) {
    (m_activeWindow ? m_activeWindow : m_window.get())->cursor().request(shape);
  }

  [[nodiscard]] RenderWindow& window() noexcept {
    return *m_window;
  }

  [[nodiscard]] const RenderWindow& window() const noexcept {
    return *m_window;
  }

  [[nodiscard]] GpuBuffer& vertexBuffer() noexcept {
    return *m_vertexBuffer;
  }

  [[nodiscard]] GpuBuffer& indexBuffer() noexcept {
    return *m_indexBuffer;
  }

  [[nodiscard]] GpuBuffer& uniformBuffer() noexcept {
    return *m_uniformBuffer;
  }

  [[nodiscard]] ShaderProgram& uiShaderProgram() noexcept {
    return *m_uiShader;
  }

  [[nodiscard]] RenderPipeline& uiPipeline() noexcept {
    return *m_uiPipeline;
  }

  [[nodiscard]] Texture2D& whiteTexture() noexcept {
    return *m_whiteTexture;
  }

  [[nodiscard]] Texture2D& fontTexture() noexcept {
    return fontPage();
  }

  // Non-null while a window owns the renderer's draw list and graphics pass.
  [[nodiscard]] RenderWindow* recordingWindow() const noexcept {
    return m_activeWindow;
  }

  void beginFrame(const Theme& theme);
  void endFrame(bool presentFrame = true);

  // Main Vulkan window only. Check presentationPending before recording.
  // Other backends and frames with completion jobs present synchronously.
  [[nodiscard]] bool presentationPending() const;
  void endFrameAsync();

  // Render an independent frame targeting any RenderWindow (e.g. detached native dock window).
  void beginFrame(RenderWindow& targetWindow, const Theme& theme, FrameClock::time_point time = FrameClock::now());

  [[nodiscard]] float transitionMs() const noexcept {
    return m_activeTheme.metrics.transitionMs;
  }

  [[nodiscard]] FrameClock::time_point frameTime() const noexcept {
    return m_frameTime;
  }

  void endFrame(RenderWindow& targetWindow, bool presentFrame = true);

  void beginLayer();
  void endLayer(float opacity);
  void pushClipRect(const Rect& rect);
  void popClipRect();
  [[nodiscard]] Rect currentClipRect() const noexcept;

  // Custom immediate geometry emitters (no ImGui rendering calls).
  void drawVerticalGradient(const Rect& rect, const Color& top, const Color& bottom, float rounding);
  void drawRectFilled(const Rect& rect, const Color& fill, float rounding = 0.0f);
  void drawRectBorder(const Rect& rect, const Color& border, float thickness = 1.0f, float rounding = 0.0f);
  void drawRectBorderGradient(const Rect& rect, const Color& borderStart, const Color& borderEnd, float thickness = 1.0f, float rounding = 0.0f);
  void drawDropShadow(const Rect& rect, float rounding = 0.0f);
  void drawRect(const Rect& rect, const Color& fill, const Color& border, float rounding = 0.0f, float borderWidth = 1.0f);
  void drawStroke(std::span<const Vec2> path, const Color& color, float thickness);
  void drawLine(const Vec2& p0, const Vec2& p1, const Color& color, float thickness = 1.5f);
  void drawBezier(const Vec2& start, const Vec2& control1, const Vec2& control2, const Vec2& end, const Color& color, float thickness = 1.5f);
  void drawHermite(const Vec2& start, const Vec2& tangentStart, const Vec2& end, const Vec2& tangentEnd, const Color& color, float thickness = 1.5f);
  void drawTitleBar(const Rect& bounds, float rounding, bool selected = true);
  [[nodiscard]] Image rasterizeAtlas(const Image& image, unsigned columns, unsigned rows, float logicalCellSize) const;
  // Source coordinates are fractions of the complete image.
  // Four square atlas patches in reading order. Offsets are in patch units
  // relative to a pixel origin. Returns false for unsupported backends.
  [[nodiscard]] bool drawAtlasPatches(Rect bounds, const Image& image, int x, int y, int size, const std::array<std::array<int, 2>, 4>& patches);
  // Clockwise or counter-clockwise perimeter order. Pass a null image for a solid quad.
  bool drawImageQuad(const std::array<Vertex2D, 4>& corners, const Image& image, BlendMode blend = BlendMode::AlphaBlend);
  void drawImageRegion(const Rect& bounds, const Image& image, Rect source, float opacity = 1.f);
  void drawImage(const Rect& bounds, const Image& image, float opacity = 1.f);
  void drawCheckmark(const Rect& box, const Color& color, float thickness = 2.0f);
  void drawText(const Vec2& pos, std::string_view text, const Color& color);
  void drawCenteredText(const Rect& bounds, std::string_view text, const Color& color);
  void drawText(const Vec2& pos, std::string_view text, const Color& color, const FontDescriptor& font, const ShapingOptions& options = {});
  [[nodiscard]] Size measureText(std::string_view text) const;
  [[nodiscard]] Size measureText(std::string_view text, const FontDescriptor& font, const ShapingOptions& options = {}) const;
  [[nodiscard]] static Color ensureReadableText(const Color& fg, const Color& bg, float minContrast = 3.5f) noexcept;

  [[nodiscard]] const DrawList& drawList() const noexcept {
    return m_drawList;
  }

  [[nodiscard]] const RenderStats& lastFrameStats() const noexcept {
    return m_device->stats();
  }

  [[nodiscard]] float pixelSize() const;

private:
  void finishFrame(RenderWindow& targetWindow, bool presentFrame, bool background);

  bool initializePrimitives(const RendererConfig& config);

  struct ImageTexture {
    std::weak_ptr<const std::vector<std::uint8_t>> pixels;
    std::unique_ptr<Texture2D> texture;
    TextureFilter filter;
  };

  struct FontAtlas;
  Texture2D& fontPage() noexcept;
  void drawRun(const Vec2& pos, const ShapedRun& run, const Color& color, const FontDescriptor& font, const Rect* center = nullptr);
  void updateProjectionUniform();
  void drawRoundedMesh(const Rect& rect, float radius, const Color& start, const Color& end, float thickness, float blur = 0.f);
  Texture2D* imageTexture(const Image& image);
  void appendCommand(DrawCommand draw);
  void appendPackedQuad(const Rect& rect, const Vec2& uv0, const Vec2& uv1, uint32_t packed, uint64_t textureHandle, const std::shared_ptr<const ImageEffect>& effect = {},
                        const EffectParameters& parameters = {});
  void appendQuad(const Rect& rect, const Vec2& uv0, const Vec2& uv1, const Color& color, std::uint64_t textureHandle, const std::shared_ptr<const ImageEffect>& effect = {},
                  const EffectParameters& parameters = {});

  void initialize(const RendererConfig& config);
  DiagnosticBag m_diagnostics;
  std::unique_ptr<RenderDevice> m_device;
  std::unique_ptr<RenderWindow> m_window;
  RenderWindow* m_activeWindow = nullptr;
  std::unique_ptr<GpuBuffer> m_vertexBuffer;
  std::unique_ptr<GpuBuffer> m_indexBuffer;
  std::unique_ptr<GpuBuffer> m_uniformBuffer;
  std::unique_ptr<ShaderProgram> m_uiShader;
  std::unique_ptr<RenderPipeline> m_uiPipeline;
  std::unique_ptr<Texture2D> m_whiteTexture;
  std::unique_ptr<FontAtlas> m_atlas;
  std::vector<ImageTexture> m_images;

  std::vector<Rect> m_clipStack;
  DrawList m_drawList;
  size_t m_layerStart = 0;
  size_t m_layerBackgrounds = 0;
  FrameClock::time_point m_frameTime{};
  Theme m_activeTheme = Theme::defaultTheme();
  std::vector<std::pair<Rect, Color>> m_backgrounds;
};

} // namespace glacier::render
