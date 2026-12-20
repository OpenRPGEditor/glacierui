#pragma once
#include "glacier/widgets/core/Widget.hpp"

namespace glacier {
class Viewport final : public Widget {
public:
  void render(render::Renderer& renderer, const Theme& theme) override {
    renderer.pushClipRect(geometry());
    Widget::render(renderer, theme);
    renderer.popClipRect();
  }
};

} // namespace glacier
