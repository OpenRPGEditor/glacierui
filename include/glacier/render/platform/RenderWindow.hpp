#pragma once
#include "glacier/core/Cursor.hpp"
#include "glacier/core/Keyboard.hpp"
#include "glacier/render/RenderJob.hpp"
#include "glacier/render/RenderStatus.hpp"
#include <mutex>

#include "glacier/core/Types.hpp"
#include "glacier/render/platform/DisplayMetrics.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace glacier {
class Image;
}

namespace glacier::render {

struct RenderWindowDesc {
  std::string title = "GlacierUI";
  std::uint32_t width = 1280;
  std::uint32_t height = 720;
  bool hasPosition = false;
  int x = 0;
  int y = 0;
  bool vsync = false;
  bool highDpi = true;
  HiDpiMode hiDpiMode = HiDpiMode::Auto;
  float userScale = 1.0f;
  void* nativeHandle = nullptr;
  bool bordered = true;
  bool popupMenu = false;
};

enum class InputEventType : std::uint8_t {
  Quit,
  Resize,
  WindowMoved,
  DpiChanged,
  MouseMove,
  MouseDown,
  MouseUp,
  MouseWheel,
  TextInput,
  KeyBackspace,
  KeyEscape,
  MouseLeave,
  KeyUp,
  KeyDown,
  KeyEnter,
  FocusLost,
  KeyLeft,
  KeyRight,
  KeyTab,
  KeySpace,
  KeyMenu,
  KeyHome,
  KeyEnd,
  KeyDelete,
  KeyUndo,
  KeyRedo,
  KeyCopy,
  KeyCut,
  KeyPaste,
  KeyOpen,
  KeyNew,
  KeySave,
  KeyFind,
  KeyFindNext,
  // One unmodified physical press, with A-Z or 0-9 in text. Editable
  // widgets still consume TextInput for the actual composed character.
  KeyCharacter,
  KeySelectAll,
  KeyFunction,
  KeyInput,
};

struct InputEvent {
  InputEventType type = InputEventType::Quit;
  std::uint32_t windowId = 0;
  float x = 0.0f;
  float y = 0.0f;
  int button = 0;
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  float pixelDensity = 1.0f;
  float displayScale = 1.0f;
  std::string text{};
  int clicks = 1;
  // Synthetic input may omit the physical button snapshot.
  std::optional<bool> leftButtonHeld{};
  bool shift = false;
  bool control = false;
  bool alt = false;
  bool meta = false;
  bool altGr = false;
  // Key follows the active layout. Physical key names refer to positions
  // on the US layout. Composed text is delivered separately via TextInput.
  Key key{Key::Unknown};
  Key physicalKey{Key::Unknown};

  [[nodiscard]] constexpr KeyModifier modifiers() const noexcept {
    KeyModifier flags{};
    if (shift) {
      flags |= KeyModifier::Shift;
    }

    if (control) {
      flags |= KeyModifier::Control;
    }

    if (alt) {
      flags |= KeyModifier::Alt;
    }

    if (meta) {
      flags |= KeyModifier::Meta;
    }

    if (altGr) {
      flags |= KeyModifier::AltGr;
    }

    return flags;
  }

  constexpr void setModifiers(KeyModifier flags) noexcept {
    shift = hasModifier(flags, KeyModifier::Shift);
    control = hasModifier(flags, KeyModifier::Control);
    alt = hasModifier(flags, KeyModifier::Alt);
    meta = hasModifier(flags, KeyModifier::Meta);
    altGr = hasModifier(flags, KeyModifier::AltGr);
  }

  [[nodiscard]] constexpr bool matches(Key shortcut, KeyModifier flags = KeyModifier::NoModifier) const noexcept {
    return shortcut != Key::Unknown && key == shortcut && modifiers() == flags;
  }

  [[nodiscard]] constexpr bool matchesPhysical(Key shortcut, KeyModifier flags = KeyModifier::NoModifier) const noexcept {
    return shortcut != Key::Unknown && physicalKey == shortcut && modifiers() == flags;
  }
};

// Separate GPU/OS primitive representing a presentable window surface & event source.
class RenderWindow : public RenderStatus {
public:
  virtual ~RenderWindow() = default;

  [[nodiscard]] Cursor& cursor() noexcept {
    return m_cursor;
  }

  [[nodiscard]] const Cursor& cursor() const noexcept {
    return m_cursor;
  }

  // Thread-safe submission. Each job runs once on the rendering thread.
  void schedule(RenderJob job);

  [[nodiscard]] virtual std::uint32_t width() const noexcept = 0;
  [[nodiscard]] virtual std::uint32_t height() const noexcept = 0;
  [[nodiscard]] virtual float dpiScale() const noexcept = 0;
  [[nodiscard]] virtual const DisplayMetrics& displayMetrics() const noexcept = 0;
  virtual void setHiDpiMode(HiDpiMode mode) = 0;

  [[nodiscard]] virtual float userScale() const noexcept {
    return displayMetrics().userScale;
  }

  virtual void setUserScale(float scale) {
    (void)scale;
  }

  [[nodiscard]] virtual std::string_view title() const noexcept = 0;

  [[nodiscard]] virtual bool isAltPressed() const noexcept {
    return false;
  }

  [[nodiscard]] virtual bool isOpen() const noexcept = 0;

  [[nodiscard]] virtual bool isNativeWindow() const noexcept {
    return false;
  }

  [[nodiscard]] virtual std::string_view graphicsDriverName() const noexcept {
    return "none";
  }

  virtual void setVisible(bool visible) {
    (void)visible;
  }

  virtual void setBordered(bool) {}

  // Convert a client-side handle into the window system's coordinate space.
  void setMoveRegion(Rect region) {
    const auto& metrics = displayMetrics();
    if (metrics.platform != PlatformKind::Wayland) {
      return;
    }

    const auto scale = metrics.effectiveRenderScale();
    setNativeMoveRegion(metrics.pixelToLogical(Rect{region.x * scale.x, region.y * scale.y, region.width * scale.x, region.height * scale.y}));
  }

  [[nodiscard]] virtual bool isBordered() const noexcept {
    return true;
  }

  // Submit a square application icon on the window thread. The provider
  // copies the pixels and returns false when native icons are unavailable.
  bool setIcon(const Image& icon);
  virtual void setTitle(std::string title) = 0;
  virtual void resize(std::uint32_t width, std::uint32_t height) = 0;

  [[nodiscard]] virtual Vec2 position() const noexcept {
    return {0.0f, 0.0f};
  }

  virtual void setPosition(int x, int y) {
    (void)x;
    (void)y;
  }

  [[nodiscard]] virtual std::uint32_t parentWindowId() const noexcept {
    return 0;
  }

  [[nodiscard]] virtual std::uint32_t nativeWindowId() const noexcept {
    return 0;
  }

  virtual bool pollEvent(InputEvent& outEvent) {
    (void)outEvent;
    return false;
  }

  virtual void beginPass(const Color& clearColor) = 0;

  virtual bool beginLayer() {
    return false;
  }

  virtual void endLayer(float) {}

  virtual void endPass() = 0;

  // Returns false when the driver cannot honor the request.
  virtual bool setVSync(bool) {
    return false;
  }

  virtual void present() = 0;

  // Keep the window alive on a Quit event until the application calls close().
  // Providers that already deliver close requests without closing need no change.
  virtual void deferCloseRequests(bool) {}

  virtual void close() = 0;

  // Reads back the current window framebuffer as tightly packed RGBA8 pixels.
  // Returns false on headless/null backends that have no pixel backing store.
  [[nodiscard]] virtual bool readPixelsRGBA8(std::vector<std::uint8_t>& outPixels, std::uint32_t& outWidth, std::uint32_t& outHeight) const {
    (void)outPixels;
    outWidth = 0;
    outHeight = 0;
    return false;
  }

private:
  Cursor m_cursor;

  virtual bool applyIcon(const Image&) {
    return false;
  }

  virtual void applyCursor(Cursor::Shape) {}

  virtual void setNativeMoveRegion(Rect) {}

  friend class Renderer;
  std::mutex m_jobMutex;
  std::vector<RenderJob> m_jobs;
  void runJobs(Renderer& renderer, RenderStage stage);
  Vec2 m_previousScale{};

public:
  // Explicit focus requests remain subject to the desktop focus policy.
  virtual void requestFocus() {}
};

} // namespace glacier::render
