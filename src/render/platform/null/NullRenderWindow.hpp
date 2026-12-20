#pragma once
#include "glacier/render/platform/RenderWindow.hpp"

namespace glacier::render {
class NullRenderWindow final : public RenderWindow {
public:
  explicit NullRenderWindow(const RenderWindowDesc& desc)
  : m_title(desc.title)
  , m_position{static_cast<float>(desc.x), static_cast<float>(desc.y)}
  , m_metrics(DisplayMetrics::computeFromPlatform(desc.width, desc.height, desc.width, desc.height, 1.0f, 1.0f, PlatformKind::Headless, desc.hiDpiMode, desc.userScale)) {}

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
    m_metrics.mode = mode;
  }

  float userScale() const noexcept override {
    return m_metrics.userScale;
  }

  void setUserScale(float scale) override {
    m_metrics.userScale = (scale > 0.0f) ? scale : 1.0f;
  }

  std::string_view title() const noexcept override {
    return m_title;
  }

  bool isOpen() const noexcept override {
    return m_open;
  }

  bool isNativeWindow() const noexcept override {
    return false;
  }

  std::string_view graphicsDriverName() const noexcept override {
    return "null";
  }

  void setTitle(std::string title) override {
    m_title = std::move(title);
  }

  void resize(std::uint32_t width, std::uint32_t height) override {
    m_metrics = DisplayMetrics::computeFromPlatform(width, height, width, height, m_metrics.pixelDensity, m_metrics.displayScale, m_metrics.platform, m_metrics.mode, m_metrics.userScale);
  }

  Vec2 position() const noexcept override {
    return m_position;
  }

  void setPosition(int x, int y) override {
    m_position = {static_cast<float>(x), static_cast<float>(y)};
  }

  void beginPass(const Color&) override {}

  void endPass() override {}

  void present() override {}

  void close() override {
    m_open = false;
  }

private:
  std::string m_title;
  Vec2 m_position{};
  DisplayMetrics m_metrics{};
  bool m_open = true;
};

} // namespace glacier::render
