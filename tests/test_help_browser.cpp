#include "HelpBrowser.hpp"

#include <cassert>
#include <chrono>
#include <fstream>

int main() {
  using enum glacier::render::InputEventType;
  glacier::render::RendererConfig config;
  config.backend = glacier::render::BackendType::Null;
  glacier::render::Renderer renderer(config);
  const auto theme = glacier::Theme::glacier();
  glacier::HelpBrowser help;
  glacier::Rect viewport{0, 0, 1200, 800};
  auto draw = [&] {
    renderer.beginFrame(theme);
    help.render(renderer, theme, viewport);
    renderer.endFrame();
  };

  auto key = [&](glacier::render::InputEventType type) {
    help.handle({.type = type}, viewport);
  };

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
  help.handle({.type = TextInput, .text = "discard"}, viewport);
  key(KeySelectAll);
  help.handle({.type = TextInput, .text = "BUDDIES"}, viewport);
  key(KeyEnter);
  draw();
  assert(help.currentPage() == "connections" && help.currentSection() == "buddies");
  key(KeyLeft);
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
  key(KeyEnter);
  assert(help.currentPage() == "export" && help.currentSection() == "generate-a-pair");
  draw();
  auto click = [&](float x, float y) {
    for (auto type : {MouseMove, MouseDown, MouseUp}) {
      help.handle({.type = type, .x = x, .y = y, .button = 1}, viewport);
    }
  };

  click(210, 191);
  assert(help.currentPage() == "start");
  draw();
  help.addPage("spacing", "# Wide spacing\n[A                    B](start)");
  help.open();
  search("wide spacing");
  auto pointer = [&](glacier::render::InputEventType type, float x) {
    help.handle({.type = type, .x = x, .y = 207, .button = 1}, viewport);
    draw();
  };

  pointer(MouseMove, 470);
  assert(renderer.window().cursor().shape() == glacier::Cursor::Shape::Pointer);
  pointer(MouseDown, 470);
  pointer(MouseUp, 800);
  assert(help.currentPage() == "spacing");
  click(470, 207);
  assert(help.currentPage() == "start");
  click(1065, 89);
  assert(!help.isOpen());
  help.open();
  assert(!help.canEdit());
  namespace fs = std::filesystem;
  std::error_code ec;
  const auto folder = fs::temp_directory_path(ec) / ("glacier-help-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  assert(!ec && fs::create_directory(folder, ec));
  const auto file = folder / "local.md";
  std::ofstream(file) << "# Example guide\n## Topic\nOriginal text";
  assert(help.addFile("local", file));
  assert(!help.addFile("local", file));
  fs::permissions(file, fs::perms::owner_read, fs::perm_options::replace, ec);
  assert(!ec);
  search("example guide");
  assert(!help.canEdit() && help.currentPage() == "local");
  fs::permissions(file, fs::perms::owner_write, fs::perm_options::add, ec);
  assert(!ec);
  help.open();
  draw();
  assert(help.canEdit());
  auto edit = [&] {
    click(1028, 130);
    draw();
    assert(help.editing());
    key(KeyEnd);
    help.handle({.type = TextInput, .text = " revised"}, viewport);
  };

  edit();
  click(185, 130);
  draw();
  help.handle({.type = TextInput, .text = "!"}, viewport);
  click(185, 130);
  draw();
  click(190, 216);
  key(KeyEnd);
  help.handle({.type = TextInput, .text = " with updates"}, viewport);
  draw();
  click(840, 130);
  draw();
  key(KeySave);
  draw();
  assert(!help.editing());
  std::string title;
  std::getline(std::ifstream(file), title);
  assert(title == "# Example guide revised!");
  std::ifstream savedPage(file);
  std::getline(savedPage, title);
  std::getline(savedPage, title);
  assert(title == "## Topic with updates");
  search("guide revised");
  assert(help.currentPage() == "local");
  edit();
  std::ofstream(file) << "# External changes";
  key(KeySave);
  assert(help.editing());
  std::getline(std::ifstream(file), title);
  assert(title == "# External changes");
  click(1028, 130);
  draw();
  assert(!help.editing());
  fs::remove_all(folder, ec);
  assert(!ec);
  viewport = {0, 0, 560, 320};
  draw();
  help.handle({.type = MouseWheel, .y = -5}, viewport);
  draw();
  key(KeyEscape);
  assert(!help.isOpen());
}
