#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/dialogs/Wizard.hpp"
#include "glacier/widgets/input/LineEdit.hpp"

#include <cstdio>
#include <cstdlib>
#include <source_location>

namespace {
void check(bool passed, std::source_location line = std::source_location::current()) {
  if (!passed) {
    std::fprintf(stderr, "Wizard check failed on line %u\n", line.line());
    std::exit(EXIT_FAILURE);
  }
}
} // namespace

int main() {
  using namespace glacier;
  using enum render::InputEventType;
  const Rect viewport{0, 0, 960, 640};
  JsonLayout details;
  DiagnosticBag diagnostics(DiagnosticBag::Sink{});
  check(details.load(R"([{"type":"LineEdit","id":"name"},{"type":"CheckBox","id":"agree","text":"Agree"}])", diagnostics));
  auto* name = details.widget("name");
  auto* agree = details.widget("agree");
  int actions = 0;
  details.action.connect([&](const auto&) { ++actions; });
  Widget summary;
  auto* edit = summary.emplaceChild<LineEdit>();
  auto* disabled = summary.emplaceChild<PushButton>("Disabled");
  disabled->setEnabled(false);
  Wizard wizard("Setup");
  int accepted = 0;
  int rejected = 0;
  int changed = 0;
  bool ready = false;
  wizard.accepted.connect([&] { ++accepted; });
  wizard.rejected.connect([&] { ++rejected; });
  wizard.currentChanged.connect([&](int index) {
    check(index == wizard.currentIndex());
    ++changed;
  });
  wizard.open();
  check(!wizard.isOpen() && !wizard.next() && !wizard.back());
  check(wizard.addPage("Missing", nullptr) == -1);
  check(wizard.addPage("Details", &details, [&] { return !details.value("name").empty(); }) == 0);
  check(wizard.addPage("Duplicate", &details) == -1);
  check(wizard.addPage("Summary", &summary, [&] { return ready; }) == 1);
  wizard.open();
  wizard.layoutIn(viewport);
  check(wizard.geometry() == Rect{160, 100, 640, 440});
  check(wizard.isOpen() && details.geometry() == wizard.pageRect() && details.isVisible() && !summary.isVisible());
  check(wizard.currentIndex() == 0 && changed == 1 && !wizard.backButton().isEnabled() && !wizard.back());
  check(name->isFocused() && !wizard.next());
  auto key = [&](render::InputEventType type, bool shift = false) { wizard.handle({.type = type, .shift = shift}, viewport); };
  auto mouse = [&](render::InputEventType type, Rect box) { wizard.handle({.type = type, .x = box.x + box.width / 2, .y = box.y + box.height / 2, .button = 1}, viewport); };
  auto click = [&](Widget& widget) {
    mouse(MouseDown, widget.geometry());
    mouse(MouseUp, widget.geometry());
  };
  key(KeyEnter);
  check(wizard.currentIndex() == 0);
  wizard.handle({.type = TextInput, .text = "Ada"}, viewport);
  check(details.value("name") == "Ada" && actions == 1);
  key(KeyTab);
  check(agree->isFocused());
  key(KeySpace);
  check(actions == 2);
  click(*agree);
  check(actions == 3);
  key(KeyTab);
  check(wizard.nextButton().isFocused());
  key(KeyTab);
  check(wizard.cancelButton().isFocused());
  key(KeyTab);
  check(name->isFocused());
  key(KeyTab, true);
  check(wizard.cancelButton().isFocused());
  key(KeyTab, true);
  key(KeyEnter);
  check(wizard.currentIndex() == 1 && changed == 2 && !details.isVisible() && summary.isVisible());
  check(wizard.backButton().isEnabled() && edit->isFocused() && wizard.nextButton().text() == "Finish");
  wizard.handle({.type = TextInput, .text = "A界"}, viewport);
  key(KeyBackspace);
  check(edit->text() == "A");
  key(KeyTab);
  check(wizard.backButton().isFocused());
  check(!wizard.next() && accepted == 0);
  key(KeySpace);
  check(wizard.currentIndex() == 0 && name->isFocused() && !edit->isFocused());
  mouse(MouseDown, wizard.nextButton().geometry());
  mouse(MouseUp, wizard.cancelButton().geometry());
  check(wizard.currentIndex() == 0 && wizard.isOpen());
  click(wizard.nextButton());
  check(wizard.currentIndex() == 1);
  click(wizard.nextButton());
  check(wizard.isOpen() && !accepted);
  ready = true;
  click(wizard.nextButton());
  check(!wizard.isOpen() && accepted == 1 && rejected == 0 && wizard.result() == DialogCode::Accepted);
  key(KeyEscape);
  check(rejected == 0);
  wizard.open();
  check(wizard.currentIndex() == 0);
  wizard.setCurrentIndex(17);
  check(wizard.currentIndex() == 0);
  wizard.setCurrentIndex(1);
  wizard.setPageTitle(1, "Review");
  wizard.setPageHandler(1, [](const auto& e) { return e.type == KeyEnter; });
  key(KeyEnter);
  check(wizard.isOpen());
  key(KeyEscape);
  check(!wizard.isOpen() && rejected == 1 && wizard.result() == DialogCode::Rejected);
  wizard.open();
  wizard.layoutIn({0, 0, 280, 160});
  check(wizard.geometry() == Rect{0, 0, 280, 160} && details.geometry() == wizard.pageRect());
  check(wizard.pageRect().bottom() <= wizard.nextButton().geometry().y);
  check(wizard.backButton().geometry().right() <= wizard.nextButton().geometry().x);
  wizard.layoutIn(viewport);
  click(wizard.cancelButton());
  check(!wizard.isOpen() && rejected == 2);
  render::RendererConfig config;
  config.backend = render::BackendType::Null;
  render::Renderer renderer(config);
  const auto theme = Theme::glacier();
  wizard.open();
  renderer.beginFrame(theme);
  wizard.render(renderer, theme);
  check(!renderer.drawList().vertices.empty());
  renderer.endFrame();
}
