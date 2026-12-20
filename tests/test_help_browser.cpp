#include "HelpBrowser.hpp"

#include <cassert>

int main() {
  using namespace glacier;
  using enum render::InputEventType;
  render::RendererConfig config;
  config.backend = render::BackendType::Null;
  render::Renderer renderer(config);
  const auto theme = Theme::glacier();
  HelpBrowser help;
  Rect viewport{0, 0, 1200, 800};
  auto draw = [&] {
    renderer.beginFrame(theme);
    help.render(renderer, theme, viewport);
    renderer.endFrame();
  };
  auto key = [&](render::InputEventType type) { help.handle({.type = type}, viewport); };
  auto search = [&](std::string text) {
    key(KeyDelete);
    help.handle({.type = TextInput, .text = text}, viewport);
    key(KeyEnter);
    draw();
  };
  assert(!help.isOpen());
  help.open();
  draw();
  assert(help.currentPage() == "start");
  search("BUDDIES");
  assert(help.currentPage() == "connections" && help.currentSection() == "buddies");
  search("another developer");
  assert(help.currentPage() == "resources" && help.currentSection() == "check-resource-paths");
  key(KeyLeft);
  assert(help.currentPage() == "connections");
  key(KeyRight);
  assert(help.currentPage() == "resources");
  search("nonexistent query");
  assert(help.currentPage() == "resources");
  help.addPage("custom", "# Custom\r\n## Advanced\r\nTry `code` with [an example](export#generate-a-pair).\n");
  search("advanced");
  assert(help.currentPage() == "custom" && help.currentSection() == "advanced");
  key(KeyDelete);
  key(KeyTab);
  key(KeyTab);
  key(KeyTab);
  key(KeyTab);
  key(KeyEnter);
  assert(help.currentPage() == "export" && help.currentSection() == "generate-a-pair");
  draw();
  auto click = [&](float x, float y) {
    for (auto type : {MouseMove, MouseDown, MouseUp})
      help.handle({.type = type, .x = x, .y = y, .button = 1}, viewport);
  };
  click(210, 191);
  assert(help.currentPage() == "start");
  draw();
  help.addPage("spacing", "# Wide spacing\n[A                    B](start)");
  help.open();
  search("wide spacing");
  auto pointer = [&](render::InputEventType type, float x) {
    help.handle({.type = type, .x = x, .y = 207, .button = 1}, viewport);
    draw();
  };
  pointer(MouseMove, 470);
  assert(renderer.window().cursor().shape() == Cursor::Shape::Pointer);
  pointer(MouseDown, 470);
  pointer(MouseUp, 800);
  assert(help.currentPage() == "spacing");
  click(470, 207);
  assert(help.currentPage() == "start");
  click(1018, 130);
  assert(!help.isOpen());
  help.open();
  viewport = {0, 0, 560, 320};
  draw();
  help.handle({.type = MouseWheel, .y = -5}, viewport);
  draw();
  key(KeyEscape);
  assert(!help.isOpen());
}
