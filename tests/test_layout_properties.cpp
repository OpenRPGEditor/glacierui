#include "glacier/widgets/containers/LayoutEditor.hpp"
#include "glacier/widgets/containers/LayoutProperties.hpp"

#include <cstdio>
#include <cstdlib>
#include <source_location>

namespace {
void require(bool condition, std::source_location line = std::source_location::current()) {
  if (!condition) {
    std::fprintf(stderr, "Layout inspector check failed on line %u\n", line.line());
    std::exit(EXIT_FAILURE);
  }
}
} // namespace

int main() {
  using enum glacier::render::InputEventType;
  glacier::LayoutEditor editor;
  editor.setGeometry({0, 0, 1120, 720});
  editor.setDesignMode(true);
  glacier::LayoutProperties properties(editor);
  properties.setGeometry({1130, 0, 320, 760});
  auto click = [&](std::string_view key, bool reset = false) {
    const auto bounds = properties.propertyRect(key);
    require(bounds.width > 0);
    require(properties.handleEvent({.type = MouseDown, .x = bounds.right() - (reset ? 10.f : 50.f), .y = bounds.y + 10, .button = 1}));
  };

  require(editor.setSource(R"([{"type":"CheckBox","id":"box","text":"Ready","action":"go","x":20,"y":24,"width":240,"height":28}])"));
  require(!properties.propertyRect("text").width);
  auto select = [&](glacier::Widget* widget) {
    require(widget != nullptr);
    const auto bounds = widget->geometry();
    for (auto type : {MouseDown, MouseUp}) {
      require(editor.handleEvent({.type = type, .x = bounds.x + 10, .y = bounds.y + 10, .button = 1}));
    }

    require(!editor.selectedPath().empty());
  };

  select(editor.preview().widget("box"));
  require(properties.propertyRect("CheckBox").y < properties.propertyRect("AbstractButton").y);
  require(properties.propertyRect("AbstractButton").y < properties.propertyRect("Widget").y);
  click("AbstractButton");
  require(!properties.propertyRect("text").width);
  click("AbstractButton");
  glacier::render::RendererConfig config;
  config.backend = glacier::render::BackendType::Null;
  config.initialWidth = 1500;
  config.initialHeight = 850;
  glacier::render::Renderer renderer(config);
  const auto theme = glacier::Theme::glacier();
  const auto open = [&](std::string_view key) {
    click(key);
    renderer.beginFrame(theme);
    properties.render(renderer, theme);
    renderer.endFrame();
    require(properties.isPopupVisible());
  };

  const auto next = [&](std::string_view key) {
    open(key);
    require(properties.handleEvent({.type = KeyDown}));
    require(properties.handleEvent({.type = KeyEnter}) && !properties.isPopupVisible());
  };

  const auto original = std::string(editor.source());
  open("horizontalTextAlignment");
  require(properties.handleEvent({.type = KeyDown}));
  require(properties.handleEvent({.type = KeyEscape}) && !properties.isPopupVisible());
  require(editor.source() == original);
  next("horizontalTextAlignment");
  next("verticalTextAlignment");
  require(editor.source().contains("center") && editor.source().contains("bottom"));
  click("horizontalTextAlignment", true);
  require(!editor.source().contains("horizontalTextAlignment"));
  const auto restored = std::string(editor.source());
  click("horizontalTextAlignment", true);
  renderer.beginFrame(theme);
  properties.render(renderer, theme);
  renderer.endFrame();
  require(!properties.isPopupVisible() && editor.source() == restored);
  require(editor.undo() && editor.source().contains("horizontalTextAlignment"));
  require(editor.redo() && editor.source() == restored);
  open("checkState");
  const auto state = properties.propertyRect("checkState");
  require(properties.handleEvent({.type = MouseDown, .x = state.right() - 70, .y = state.bottom() + 40, .button = 1}));
  require(!properties.isPopupVisible());
  require(editor.preview().value("box") == "partial" && editor.source().contains("tristate"));
  click("checked");
  require(editor.preview().value("box") == "false" && !editor.source().contains("checkState"));
  require(editor.undo() && editor.preview().value("box") == "partial");
  click("tristate");
  require(editor.preview().value("box") == "true");
  click("enabled");
  require(!editor.preview().widget("box")->isEnabled());
  click("enabled", true);
  require(editor.preview().widget("box")->isEnabled() && !editor.source().contains("enabled"));
  auto edit = [&](std::string_view key, std::string value) {
    click(key);
    require(properties.handleEvent({.type = TextInput, .text = std::move(value)}));
    require(properties.handleEvent({.type = KeyEnter}));
  };

  click("width");
  require(properties.handleEvent({.type = TextInput, .text = "7"}));
  require(properties.handleEvent({.type = KeySelectAll}));
  require(properties.handleEvent({.type = TextInput, .text = "180"}));
  require(properties.handleEvent({.type = KeyEnter}));
  require(editor.preview().widget("box")->geometry().width == 180);
  const auto before = std::string(editor.source());
  edit("width", "-1");
  require(editor.source() == before && editor.isValid());
  require(properties.handleEvent({.type = KeyEscape}));
  edit("text", "À jour");
  require(editor.source().contains("À jour") && editor.source().contains("go"));
  require(editor.undo() && editor.source() == before);
  require(editor.redo() && editor.source().contains("À jour"));
  require(editor.setSource(R"([{"type":"HBox","children":["First",{"type":"LineEdit","id":"second","text":"Old"}]}])"));
  select(editor.preview().widget("second"));
  require(editor.selectedPath().size() == 2);
  edit("text", "New");
  require(editor.preview().value("second") == "New" && editor.source().contains("First"));
  require(editor.setSource(R"("Short")"));
  select(editor.preview().rootWidget());
  click("translatable");
  require(editor.source().contains("translatable") && editor.source().contains("Short"));
  require(editor.undo() && editor.source() == R"("Short")");
  properties.setGeometry({1130, 0, 300, 140});
  const auto first = properties.propertyRect("text");
  require(properties.handleEvent({.type = MouseMove, .x = first.x + 10, .y = first.y + 5}));
  require(properties.handleEvent({.type = MouseWheel, .y = -1}));
  require(properties.propertyRect("text").y < first.y);
  require(!editor.setSource("{") && !properties.propertyRect("text").width);
}
