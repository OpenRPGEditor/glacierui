#pragma once
#include "glacier/widgets/input/AbstractSlider.hpp"
#include "glacier/widgets/input/DialStyle.hpp"

namespace glacier {
class Dial : public AbstractSlider {
public:
  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "Dial";
  }

  using Style = DialStyle;

  [[nodiscard]] Style dialStyle() const noexcept {
    return m_style;
  }

  void setDialStyle(Style style) noexcept {
    m_style = style;
  }

  explicit Dial(Widget* parent = nullptr)
  : AbstractSlider(0, 100, 0, parent) {}

  [[nodiscard]] Size sizeHint() const override {
    return {80, 80};
  }

  [[nodiscard]] std::optional<float> connectionRadius() const noexcept override;
  void setValueFromPoint(Vec2 point) override;

protected:
  void paint(render::Renderer&, const Theme&) override;
  void paintFocus(render::Renderer&, const Theme&) override;

private:
  Style m_style = Style::Classic;
};
} // namespace glacier
