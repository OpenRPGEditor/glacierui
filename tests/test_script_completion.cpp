#include "glacier/core/Theme.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/widgets/input/ScriptEditor.hpp"

#include <cstdlib>
#include <iostream>
#include <source_location>
#include <string>
#include <string_view>

namespace {
namespace render = glacier::render;
using enum render::InputEventType;

void check(bool ok, std::source_location line = std::source_location::current()) {
  if (!ok) {
    std::cerr << "Script completion check failed on line " << line.line() << '\n';
    std::exit(EXIT_FAILURE);
  }
}

glacier::ScriptResolution symbols(std::string_view text, size_t cursor) {
  const auto dot = text.substr(0, cursor).rfind('.');
  if (dot == std::string_view::npos) {
    return {};
  }

  const auto last = text.find_first_of("(); ", cursor);
  return {
      .begin = dot + 1,
      .end = last == std::string_view::npos ? text.size() : last,
      .type = "Point",
      .suggestions = {{.name = "start", .type = "int", .declaration = "int start"}, {.name = "stop", .type = "int", .declaration = "int stop"}},
      .member = true,
  };
}

void diagnosticLocation() {
  glacier::ScriptEditor editor;
  editor.setGeometry({.width = 500, .height = 220});
  editor.setText("first\n点x\nlast");
  editor.selectAll();
  editor.goToLocation(2, 2);
  check(editor.cursorLine() == 1 && editor.cursorPosition() == std::string_view("first\n点").size() && !editor.hasSelectedText());
  editor.goToLocation(0, 0);
  check(editor.cursorPosition() == 0);
  editor.goToLocation(100, 100);
  check(editor.cursorPosition() == editor.text().size());
  editor.goToLocation(2);
  check(editor.cursorPosition() == 6);
}

void keyboard() {
  glacier::ScriptEditor editor;
  editor.setGeometry({.width = 500, .height = 220});
  editor.setFocused(true);
  editor.setTypeResolver(symbols);
  editor.setText("点.stale();");
  check(editor.resolveAt(1).suggestions.empty());
  check(editor.resolveAt(editor.text().size() + 1).suggestions.empty());
  for (int step = 0; step < 4; ++step) {
    check(editor.handleEvent({.type = KeyRight}));
  }

  int changed{};
  editor.textChanged.connect([&](std::string_view) {
    ++changed;
  });

  check(!editor.handleEvent({.type = KeySpace, .control = true, .alt = true}));
  check(editor.handleEvent({.type = KeySpace, .control = true}));
  check(editor.completionVisible() && editor.completion().type == "Point" && editor.completion().suggestions.size() == 2);
  check(editor.handleEvent({.type = KeyDown}) && changed == 0);
  check(editor.handleEvent({.type = KeyTab}) && !editor.completionVisible());
  check(editor.text() == "点.stop();" && changed == 1 && editor.cursorPosition() == std::string_view("点.stop").size());
  check(editor.requestCompletion());
  check(editor.handleEvent({.type = KeyEscape}) && changed == 1);
  check(editor.handleEvent({.type = KeyEnter}) && editor.text() == "点.stop\n();" && changed == 2);
  editor.setText("p");
  check(editor.handleEvent({.type = KeyEnd}));
  check(editor.handleEvent({.type = TextInput, .text = "."}) && editor.completionVisible());
  check(editor.handleEvent({.type = KeyUp}) && editor.handleEvent({.type = KeyEnter}) && editor.text() == "p.stop");
  check(editor.requestCompletion());
  editor.handleEvent({.type = FocusLost});
  check(!editor.completionVisible());
  editor.setFocused(true);
  check(!editor.completionVisible());
  editor.selectAll();
  check(!editor.requestCompletion() && editor.selectedText() == "p.stop");
  editor.deselect();
  check(editor.requestCompletion());
  editor.setText("new");
  check(!editor.completionVisible());
  editor.setTypeResolver([](std::string_view, size_t cursor) -> glacier::ScriptResolution {
    return {.begin = cursor, .end = cursor + 100, .type = {}, .suggestions = {{.name = "bad", .type = {}, .declaration = {}}}};
  });

  check(!editor.requestCompletion());
  editor.setLanguage({.name = "Plain"});
  check(!editor.handleEvent({.type = KeySpace, .control = true}));
  check(editor.handleEvent({.type = KeyTab}) && editor.text() == "  new");
}

void mouse() {
  render::Renderer renderer({.backend = render::BackendType::Null});
  check(renderer.isValid());
  const auto theme = glacier::Theme::dark();
  glacier::ScriptEditor editor;
  editor.setGeometry({.width = 480, .height = 240});
  editor.setFocused(true);
  editor.setTypeResolver(symbols);
  check(editor.handleEvent({.type = TextInput, .text = "p."}));
  check(editor.completionVisible());
  renderer.beginFrame(theme);
  editor.render(renderer, theme);
  const float top = 5 + renderer.measureText("Mg").height + 4;
  renderer.endFrame(false);
  const float middle = top + 8;
  check(editor.handleEvent({.type = MouseDown, .x = 130, .y = middle, .button = 1}));
  check(editor.handleEvent({.type = MouseUp, .x = 0, .y = 0, .button = 1}));
  check(editor.text() == "p." && editor.completionVisible());
  check(editor.handleEvent({.type = MouseDown, .x = 130, .y = middle, .button = 1}));
  check(editor.handleEvent({.type = MouseUp, .x = 130, .y = middle, .button = 1}));
  check(editor.text() == "p.start" && !editor.completionVisible());
}
} // namespace

int main() {
  diagnosticLocation();
  keyboard();
  mouse();
}
