#include "glacier/core/Theme.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/dialogs/ModalStack.hpp"
#include "glacier/widgets/windows/Window.hpp"
#include <cstdio> // IWYU pragma: keep (stderr)
#include <cstdlib>
#include <print>
#include <source_location>

namespace {
namespace render = glacier::render;

void require(bool condition, std::source_location location = std::source_location::current()) {
  if (!condition) {
    std::println(stderr, "Modal stack test failed at line {}", location.line());
    std::quick_exit(EXIT_FAILURE);
  }
}

class Prompt final : public glacier::Dialog {
public:
  explicit Prompt(const char* name, glacier::Widget* parent = nullptr)
  : Dialog(name, {.x = 100, .y = 100, .width = 400, .height = 260}, parent) {}

  void render(render::Renderer& /*renderer*/, const glacier::Theme& /*theme*/) override {
    ++paints;
  }

  int paints{};
};

void checkInterruption() {
  using enum render::InputEventType;
  glacier::ModalStack stack;
  Prompt edit("Edit");
  Prompt picker("Pick", &edit);
  Prompt interrupt("Quit", &picker);
  int finished{};
  int rejected{};
  int picks{};
  edit.finished.connect([&](auto) {
    ++finished;
  });
  picker.finished.connect([&](auto) {
    ++finished;
  });
  interrupt.rejected.connect([&] {
    ++rejected;
  });
  require(stack.push(edit, [](const auto&, auto) {}));
  require(stack.push(picker, [&](const auto&, auto) {
    ++picks;
  }));
  require(stack.push(interrupt, [&](const auto&, auto) {
    glacier::Window& window = interrupt;
    window.setOpen(false);
    window.setOpen(false);
    window.setOpen(true);
  }));
  require(stack.handle({.type = MouseDown, .button = 1}, {}));
  require(stack.handle({.type = MouseDown, .button = 3}, {}));
  require(stack.handle({.type = MouseUp, .button = 3}, {}));
  require(picks == 2);
  picks = 0;
  require(stack.handle({.type = MouseUp, .button = 1}, {}));
  require(interrupt.isOpen() && stack.size() == 2 && stack.top() == &picker);
  require(edit.isOpen() && picker.isOpen() && finished == 0 && rejected == 0 && picks == 0);

  // The old interruption has ended. Only the new session should receive Escape.
  require(stack.push(interrupt, [&](const auto&, auto) {
    interrupt.reject();
  }));
  require(stack.handle({.type = KeyEscape}, {}));
  require(rejected == 1 && finished == 0 && stack.size() == 2 && stack.top() == &picker);
  require(stack.handle({.type = KeyEnter}, {}) && picks == 1);
  require(edit.isOpen() && picker.isOpen() && finished == 0);
}
} // namespace

int main() {
  checkInterruption();
  using enum render::InputEventType;
  glacier::ModalStack stack;
  Prompt edit("Editor");
  Prompt picker("Select an image");
  Prompt exitPrompt("Quit");
  int edited{};
  int picked{};
  const auto select = [&](const auto&) {
    ++picked;
  };
  require(stack.push(edit, [&](const auto&, auto) {
    ++edited;
  }));
  require(!stack.push(edit, [](const auto&, auto) {}));
  require(stack.push(picker, [&](const auto& event, auto) {
    select(event);
  }));
  require(stack.push(exitPrompt, [&](const auto& event, auto) {
    if (event.type == KeyEscape) {
      exitPrompt.reject();
    }
  }));
  require(stack.size() == 3 && stack.top() == &exitPrompt);
  render::Renderer renderer({.backend = render::BackendType::Null});
  stack.render(renderer, glacier::Theme::dark());
  require(edit.paints == 1 && picker.paints == 1 && exitPrompt.paints == 1);
  require(!stack.handle({.type = Quit}, {}));
  require(stack.handle({.type = KeyEscape}, {}));
  require(picker.isOpen() && edit.isOpen() && stack.top() == &picker);
  require(edited == 0 && picked == 0);
  require(stack.handle({.type = KeyEnter}, {}));
  require(edited == 0 && picked == 1);
  // A generic window owner must also end the old modal session.
  glacier::Window& window = picker;
  window.setOpen(false);
  window.setOpen(true);
  require(stack.top() == &edit);
  {
    Prompt transient("Transient");
    require(stack.push(transient, [](const auto&, auto) {}));
  }

  require(stack.top() == &edit && stack.size() == 1);
  require(stack.push(picker, [&](const auto&, auto) {
    picker.accept();
    exitPrompt.setOpen(true);
    require(stack.push(exitPrompt, [&](const auto&, auto) {
      require(stack.remove(exitPrompt));
    }));
  }));
  require(stack.handle({.type = MouseDown, .button = 1}, {}));
  require(stack.handle({.type = MouseUp, .button = 1}, {}));
  require(stack.top() == &exitPrompt && stack.handle({.type = KeyEnter}, {}));
  require(stack.top() == &edit && exitPrompt.isOpen());
  require(stack.handle({.type = KeyEnter}, {}) && edited == 1);
  edit.reject();
  require(stack.empty() && !stack.handle({.type = KeyEnter}, {}));
}
