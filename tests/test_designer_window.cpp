#include "EditorPrompt.hpp"
#include "glacier/widgets/windows/DesignerWindow.hpp"

#include <cassert>

int main() {
  using enum glacier::render::InputEventType;
  glacier::render::RendererConfig config;
  config.backend = glacier::render::BackendType::Null;
  glacier::render::Renderer renderer(config);
  const auto theme = glacier::Theme::glacier();
  auto& window = renderer.window();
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
