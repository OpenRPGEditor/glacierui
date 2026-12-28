#include "EditorPrompt.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/containers/LayoutEditor.hpp"
#include "glacier/widgets/windows/DesignerWindow.hpp"
#include "TextFileDialogPriv.hpp"

#include <cassert>
#include <chrono>
#include <cstdio> // IWYU pragma: keep (stderr)
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <print>
#include <source_location>
#include <string>
#include <system_error>

namespace {
namespace fs = std::filesystem;
namespace render = glacier::render;

void require(bool passed, std::source_location location = std::source_location::current()) {
  if (!passed) {
    std::println(stderr, "Designer text check failed at line {}", location.line());
    std::quick_exit(EXIT_FAILURE);
  }
}

std::string readFile(const fs::path& path) {
  std::ifstream input(path, std::ios::binary);
  require(input.is_open());
  return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

void checkTextFiles() {
  using enum render::InputEventType;
  const glacier::Rect screen{.x = 0, .y = 0, .width = 960, .height = 560};
  std::error_code error;
  const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
  const auto root = fs::canonical(".", error) / ("designer-text-" + std::to_string(stamp));

  require(!error && fs::create_directory(root, error));

  const auto file = root / "caption.ui.json";
  const auto text = root / "caption.txt";
  std::ofstream(text, std::ios::binary) << "Keep this";

  glacier::LayoutEditor editor;
  editor.setGeometry(screen);
  editor.setDesignMode(true);
  require(editor.setSource(R"([{"type":"Label","id":"caption","text":"Original"}])"));

  const auto select = [&] {
    const auto* caption = editor.preview().widget("caption");
    require(caption != nullptr);
    const auto center = glacier::util::rectCenter(caption->geometry());

    for (const auto type : {MouseDown, MouseUp}) {
      require(editor.handleEvent({.type = type, .x = center.x, .y = center.y, .button = 1}));
    }

    require(editor.selectedIndex() == 0);
  };

  // No native window means the built-in picker handles confirmation.
  glacier::TextFileDialog dialog(editor);
  const auto key = [&](render::InputEventType type) {
    dialog.handle({.type = type}, screen);
  };

  const auto start = [&] {
    select();
    dialog.prepare(file);
    require(dialog.action().isEnabled());
    dialog.action().trigger();
    require(dialog.isOpen());
  };

  select();
  dialog.prepare({});
  require(!dialog.action().isEnabled());
  require(editor.save(file));
  dialog.prepare(file, false);
  require(!dialog.action().isEnabled());

  start();
  key(KeyEnter);
  require(dialog.isOpen() && readFile(text) == "Keep this");
  key(KeyEscape);
  require(!dialog.isOpen() && !editor.selectedTextFromFile() && readFile(text) == "Keep this");

  start();
  key(KeyEnter);
  key(KeyEnter);
  require(!dialog.isOpen() && editor.selectedTextFromFile() && readFile(text) == "Original");
  const std::string linked(editor.source());

  start();
  key(KeySelectAll);
  dialog.handle({.type = TextInput, .text = "Cancel me"}, screen);
  key(KeyEscape);
  require(!dialog.isOpen() && editor.source() == linked && readFile(text) == "Original");

  start();
  key(KeySelectAll);
  dialog.handle({.type = TextInput, .text = "First"}, screen);
  key(KeyEnter);
  dialog.handle({.type = TextInput, .text = "Second"}, screen);
  key(KeySave);
  require(!dialog.isOpen() && editor.source() == linked && readFile(text) == "First\nSecond");

  start();
  key(KeySelectAll);
  dialog.handle({.type = TextInput, .text = "Draft"}, screen);
  std::ofstream(text, std::ios::binary) << "External change";
  key(KeySave);
  key(KeyEscape);
  require(dialog.isOpen() && readFile(text) == "External change");
  key(KeySave);
  key(KeyEnter);
  require(!dialog.isOpen() && readFile(text) == "Draft");

  // Losing the linked file must not discard the draft or recreate the file.
  start();
  key(KeySelectAll);
  dialog.handle({.type = TextInput, .text = "Recoverable draft"}, screen);
  require(fs::remove(text, error));
  key(KeySave);
  key(KeyEnter);
  require(dialog.isOpen() && !fs::exists(text, error));
  std::ofstream(text, std::ios::binary) << "Draft";
  key(KeySave);
  require(!dialog.isOpen() && readFile(text) == "Recoverable draft");

  start();
  key(KeySelectAll);
  key(KeyBackspace);
  key(KeySave);
  require(!dialog.isOpen() && readFile(text).empty());

  start();
  key(KeyEscape);
  require(!dialog.isOpen() && editor.source() == linked);

  fs::remove_all(root, error);
  require(!error);
}
} // namespace

int main() {
  using enum glacier::render::InputEventType;
  glacier::render::RendererConfig config;
  config.backend = glacier::render::BackendType::Null;
  glacier::render::Renderer renderer(config);
  const auto theme = glacier::Theme::glacier();
  auto& window = renderer.window();
  checkTextFiles();

  glacier::DesignerWindow designer(window);
  int replacements = 0;
  designer.documentChanging.connect([&] {
    ++replacements;
  });

  assert(designer.open());
  designer.setDocument(R"([{"type":"LineEdit","id":"name","text":"Start"}])");
  assert(replacements == 2 && !designer.modified());
  auto& form = designer.editor();
  const auto id = form.preview().widget("name")->objectId();
  assert(form.preview().setValue("name", "Edited"));
  for (int i = 0; i < 4; ++i) {
    form.setDesignMode(i % 2 == 0);
    assert(designer.update(renderer, theme, false));
    assert(form.preview().value("name") == "Edited" && form.preview().widget("name")->objectId() == id);
  }

  assert(!designer.modified());
  form.addSpring();
  assert(designer.modified() && !designer.open());
  designer.requestClose();
  assert(designer.closePending() && designer.update(renderer, theme, false));
  glacier::EditorPrompt prompt;
  int saved = 0;
  int discarded = 0;
  const auto ask = [&] {
    prompt.ask(
        "Unsaved layout", "Save edits?",
        [&] {
          ++saved;
          prompt.inform("Saved", "Updated");
        },
        [&] {
          ++discarded;
        });
  };

  const glacier::Rect screen{0, 0, 600, 400};
  ask();
  prompt.handle({.type = KeyEscape}, screen);
  assert(!prompt.isOpen() && !saved && !discarded);
  ask();
  prompt.handle({.type = KeyEnter}, screen);
  assert(prompt.isOpen() && saved == 1 && !discarded);
  prompt.handle({.type = KeySpace}, screen);
  assert(!prompt.isOpen());
  prompt.ask("Invalid layout", "Discard edits?", {}, [&] {
    ++discarded;
  });

  prompt.handle({.type = KeyEnter}, screen);
  assert(!prompt.isOpen() && !discarded);
}
