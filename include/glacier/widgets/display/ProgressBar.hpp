#pragma once

#include "glacier/widgets/core/Widget.hpp"

namespace glacier {

class ProgressBar : public Widget {
public:
  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "ProgressBar";
  }

  explicit ProgressBar(float minVal = 0.0f, float maxVal = 100.0f, float value = 0.0f, Widget* parent = nullptr);

  [[nodiscard]] float value() const noexcept {
    return m_value;
  }

  void setValue(float value);
  void setRange(float minVal, float maxVal) noexcept;
  [[nodiscard]] float progress() const noexcept;

  [[nodiscard]] Size sizeHint() const override;
  Signal<float> valueChanged;

protected:
  void paint(render::Renderer& renderer, const Theme& theme) override;

private:
  Transition<float> m_fill;
  float m_min = 0.0f;
  float m_max = 100.0f;
  float m_value = 0.0f;
};

} // namespace glacier
