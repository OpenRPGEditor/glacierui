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
  assert(script);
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
}
