#pragma once
#include "glacier/widgets/input/AbstractSlider.hpp"

namespace glacier {
class ScrollBar : public AbstractSlider {
public:
  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "ScrollBar";
  }

  explicit ScrollBar(Orientation orientation = Orientation::Vertical, Widget* parent = nullptr)
  : AbstractSlider(0, 100, 0, parent)
  , m_vertical(orientation == Orientation::Vertical) {}

  void setAutoHide(bool enabled) {
    if (m_autoHide != enabled) {
      m_autoHide = enabled;
      updateGeometry();
    }
  }

  [[nodiscard]] bool autoHide() const noexcept {
    return m_autoHide;
  }

  [[nodiscard]] bool isVisible() const noexcept override {
    return Widget::isVisible() && (!m_autoHide || maximum() > minimum());
  }

  void setPageStep(float page) noexcept {
    if (page > 0) {
      m_page = page;
    }
  }

  [[nodiscard]] Rect thumbRect() const;

  [[nodiscard]] Size sizeHint() const override {
    return m_vertical ? Size{16, 140} : Size{140, 16};
  }

  void setValueFromPoint(Vec2 point) override;

protected:
  void paint(render::Renderer&, const Theme&) override;

private:
  bool m_autoHide = true;
  bool m_vertical;
  float m_page = 20;
};
} // namespace glacier
