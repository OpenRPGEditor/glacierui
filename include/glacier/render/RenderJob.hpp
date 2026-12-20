#pragma once
#include <functional>

namespace glacier::render {
class Renderer;
class RenderWindow;
enum class RenderStage {
  Background,
  Overlay,
  AfterPresent,
  AfterFrame
};

struct RenderJob {
  RenderStage stage;
  std::function<void(Renderer&, RenderWindow&)> run;
};
} // namespace glacier::render
