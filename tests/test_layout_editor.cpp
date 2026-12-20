#include "glacier/widgets/containers/LayoutEditor.hpp"
#include "glacier/widgets/input/ScriptEditor.hpp"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>

int main() {
  using namespace glacier;
  using enum render::InputEventType;

  Widget panel;
  auto* editor = panel.emplaceChild<LayoutEditor>();
  editor->setGeometry({12, 36, 1040, 600});
  assert(editor->parentWidget() == &panel);
  constexpr auto layout = R"(["Name",{"type":"PushButton","id":"run","text":"Run","action":"go"}])";
  assert(editor->setSource(layout));
  auto* run = editor->preview().widget("run");
  assert(run);
  JsonLayoutEvent lastEvent;
  editor->action.connect([&](const auto& event) { lastEvent = event; });
  const auto bounds = run->geometry();
  render::InputEvent click{.type = MouseDown, .x = bounds.x + bounds.width / 2, .y = bounds.y + bounds.height / 2, .button = 1};
  editor->handleEvent(click);
  click.type = MouseUp;
  editor->handleEvent(click);
  assert(lastEvent.id == "run" && lastEvent.action == "go");

  auto* script = dynamic_cast<ScriptEditor*>(editor->findChild("ScriptEditor"));
  assert(script && !editor->isJsonVisible());
  const auto fullWidth = editor->preview().geometry().width;
  assert(fullWidth > 980);
  editor->setJsonVisible(true);
  assert(editor->isJsonVisible() && editor->preview().geometry().width < fullWidth);
  assert(editor->handleEvent({.type = KeyTab, .shift = true}));
  assert(script->isFocused());
  assert(editor->handleEvent({.type = TextInput, .text = "#"}));
  assert(!editor->isValid() && !editor->error().empty());
  assert(editor->preview().widget("run") == run);
  assert(editor->undo() && editor->isValid() && editor->source() == layout);
  assert(editor->redo() && !editor->isValid());
  assert(editor->undo());
  assert(!editor->undo());

  click = {.type = MouseDown, .x = 96, .y = 56, .button = 1};
  editor->handleEvent(click);
  click.type = MouseUp;
  editor->handleEvent(click);
  assert(editor->source().contains("\"Label\"") && editor->isValid());
  assert(!editor->redo());
  assert(editor->undo() && editor->source() == layout);

  std::error_code ec;
  const auto directory = std::filesystem::temp_directory_path(ec) / ("glacier-editor-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  assert(!ec && std::filesystem::create_directory(directory, ec));
  const auto file = directory / "form.json";
  assert(editor->save(file));
  assert(!editor->setSource("{"));
  assert(!editor->save(file));
  assert(editor->load(file) && editor->source() == layout);
  assert(!editor->load(directory / "missing.json") && editor->source() == layout);
  assert(!editor->save(directory / "missing" / "form.json"));
  assert(std::filesystem::remove(file, ec));
  assert(std::filesystem::remove(directory, ec));

  editor->setDesignMode(true);
  assert(editor->designMode() && editor->snapToGrid());
  const auto area = editor->preview().geometry();
  const auto drag = [&](Vec2 start, Vec2 end) {
    const std::string before(editor->source());
    assert(editor->handleEvent({.type = MouseDown, .x = start.x, .y = start.y, .button = 1}));
    assert(editor->handleEvent({.type = MouseMove, .x = end.x, .y = end.y, .leftButtonHeld = true}));
    assert(editor->source() == before);
    assert(editor->handleEvent({.type = MouseUp, .x = end.x, .y = end.y, .button = 1}));
  };
  const auto position = [&](int i) { return editor->preview().childAt(i)->geometry().pos() - area.pos(); };
  assert(editor->isPaletteVisible());
  const auto sample = editor->paletteItem("Label");
  assert(sample.width > 0);
  drag(sample.pos() + Vec2{10, 10}, area.pos() + Vec2{51, 162});
  assert(editor->isValid() && editor->preview().isCanvas());
  assert(editor->selectedIndex() == 2 && (position(2) == Vec2{48, 160}));
  assert(editor->undo() && editor->source() == layout && !editor->preview().isCanvas());
  assert(editor->redo() && editor->preview().childCount() == 3);

  editor->setSnapToGrid(false);
  drag(area.pos() + Vec2{50, 162}, area.pos() + Vec2{83, 211});
  assert((position(2) == Vec2{81, 209}));
  assert(editor->handleEvent({.type = KeyRight}));
  assert(editor->handleEvent({.type = KeyDown, .shift = true}));
  assert((position(2) == Vec2{82, 217}));
  const auto start = editor->preview().childAt(2)->geometry();
  drag({start.right(), start.bottom()}, {start.right() + 23, start.bottom() + 6});
  assert((editor->preview().childAt(2)->geometry().size() == Size{start.width + 23, start.height + 6}));
  assert(editor->handleEvent({.type = KeyDelete}));
  assert(editor->selectedIndex() == -1 && editor->preview().childCount() == 2);
  assert(editor->undo() && editor->preview().childCount() == 3);
  editor->setDesignMode(false);
  lastEvent = {};
  run = editor->preview().widget("run");
  assert(run);
  click = {.type = MouseDown, .x = run->geometry().x + 4, .y = run->geometry().y + 4, .button = 1};
  editor->handleEvent(click);
  click.type = MouseUp;
  editor->handleEvent(click);
  assert(lastEvent.action == "go");
  editor->setJsonVisible(false);
  editor->setConnectionMode(true);
  assert(editor->setSource(R"([{"type":"PushButton","text":"Run","x":16,"y":48},{"text":"Status","x":416,"y":48},{"type":"LineEdit","x":416,"y":144}])"));
  const auto point = [&](int index) { return editor->preview().childAt(index)->geometry().pos() + Vec2{4, 4}; };
  drag(point(0), point(1));
  assert(editor->handleEvent({.type = MouseDown, .x = point(1).x + 5, .y = point(1).y + 5, .button = 1}));
  assert(editor->preview().connections().size() == 1 && editor->preview().connections()[0].slot == "show");
  drag(point(1), point(2));
  assert(editor->source().contains("buddy"));
  assert(editor->undo() && !editor->source().contains("buddy"));
  assert(editor->undo() && editor->preview().connections().empty());
  editor->setConnectionMode(false);
  const auto check = editor->paletteItem("CheckBox");
  assert(check.width > 0);
  drag(check.pos() + Vec2{120, 14}, area.pos() + Vec2{80, 200});
  assert(editor->preview().childAt(3)->styleType() == "CheckBox");
  assert(editor->undo() && editor->preview().childCount() == 3);
  editor->setPaletteVisible(false);
  assert(!editor->isPaletteVisible() && editor->preview().geometry().width > area.width);
  editor->setPaletteVisible(true);
  const auto labelItem = editor->paletteItem("Label");
  const Vec2 title = labelItem.pos() + Vec2{10, -12};
  assert(editor->handleEvent({.type = MouseDown, .x = title.x, .y = title.y, .button = 1}));
  assert(editor->paletteItem("Label").width == 0);
  assert(editor->handleEvent({.type = MouseDown, .x = title.x, .y = title.y, .button = 1}));
  assert(editor->paletteItem("Label").width > 0);
  const auto filter = labelItem.pos() + Vec2{20, -42};
  assert(editor->handleEvent({.type = MouseDown, .x = filter.x, .y = filter.y, .button = 1}));
  assert(editor->handleEvent({.type = TextInput, .text = "dIaL"}));
  assert(editor->paletteItem("Dial").width > 0 && editor->paletteItem("Label").width == 0);
  for (int i = 0; i < 4; ++i)
    assert(editor->handleEvent({.type = KeyBackspace}));
  editor->setGeometry({0, 0, 800, 360});
  const auto startY = editor->paletteItem("Dial").y;
  editor->handleEvent({.type = MouseMove, .x = 70, .y = 180});
  assert(editor->handleEvent({.type = MouseWheel, .y = -3}));
  assert(editor->paletteItem("Dial").y < startY);
}
