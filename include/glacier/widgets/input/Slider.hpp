#pragma once

#include "glacier/widgets/input/AbstractSlider.hpp"

#include <algorithm>
#include <string>
#include <string_view>

namespace glacier {

class Slider : public AbstractSlider {
public:
  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "Slider";
  }

  explicit Slider(float minVal = 0.0f, float maxVal = 1.0f, float value = 0.0f, Widget* parent = nullptr);

  void setFormat(std::string fmt) {
    m_format = std::move(fmt);
  }

  [[nodiscard]] std::string_view format() const noexcept {
    return m_format;
  }

  static constexpr float skKnobWidth = 18.0f;

  [[nodiscard]] Rect trackRect() const noexcept;
  [[nodiscard]] Rect knobRect() const noexcept;
  [[nodiscard]] Rect hitRect() const noexcept;

  void setValueFromPoint(Vec2 point) override {
    setValueFromPosition(point.x);
  }

  void setValueFromPosition(float x);

  [[nodiscard]] Size sizeHint() const override;

protected:
  void paintFocus(render::Renderer&, const Theme&) override;
  void paint(render::Renderer& renderer, const Theme& theme) override;

private:
  std::string m_format = "%.2f";
};

} // namespace glacier
