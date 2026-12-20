#pragma once
#include "glacier/widgets/input/AbstractSlider.hpp"

namespace glacier {
class Dial : public AbstractSlider {
public:
  [[nodiscard]] std::string_view styleType() const noexcept override { return "Dial"; }

  explicit Dial(Widget* parent = nullptr)
  : AbstractSlider(0, 100, 0, parent) {}

  [[nodiscard]] Size sizeHint() const override { return {80, 80}; }

  void setValueFromPoint(Vec2 point) override;

protected:
  void paint(render::Renderer&, const Theme&) override;
  void paintFocus(render::Renderer&, const Theme&) override;
};
} // namespace glacier
