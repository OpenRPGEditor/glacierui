#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/input/LineEdit.hpp"

#include <cstdio>
#include <cstdlib>
#include <source_location>

namespace {
void require(bool passed, std::source_location location = std::source_location::current()) {
  if (!passed) {
    std::fprintf(stderr, "JSON layout check failed at %s:%u\n", location.file_name(), location.line());
    std::exit(EXIT_FAILURE);
  }
}
} // namespace

int main() {
  using namespace glacier;
  using enum render::InputEventType;
  DiagnosticBag diagnostics(DiagnosticBag::Sink{});
  struct PluginButton final : PushButton {};
  JsonLayout flow;
  flow.setGeometry({0, 0, 800, 100});
  require(flow.load(
      R"({"type":"HBox","children":[{"text":"Name","buddy":"name"},{"type":"LineEdit","id":"name","tabIndex":2},{"type":"Spring"},{"type":"PushButton","id":"skip","tabStop":false},{"type":"PushButton","id":"go","tabIndex":1}]})",
      diagnostics));
  const auto springWidth = flow.childAt(2)->geometry().width;
  flow.setGeometry({0, 0, 1000, 100});
  require(flow.childAt(2)->geometry().width > springWidth);
  require(flow.handleEvent({.type = KeyTab}) && flow.widget("go")->isFocused());
  require(flow.handleEvent({.type = KeyTab}) && flow.widget("name")->isFocused());
  require(flow.handleEvent({.type = KeyTab, .shift = true}) && flow.widget("go")->isFocused());
  const auto label = flow.childAt(0)->geometry();
  require(flow.handleEvent({.type = MouseDown, .x = label.x + 1, .y = label.y + 1, .button = 1}));
  require(flow.widget("name")->isFocused());
  DiagnosticBag invalidBuddy(DiagnosticBag::Sink{});
  require(!flow.load(R"([{"text":"Broken","buddy":"missing"}])", invalidBuddy));
  require(flow.widget("name")->isFocused());
  JsonLayout plugin;
  plugin.setGeometry({0, 0, 260, 100});
  require(plugin.factory().registerType<PluginButton>("RunTool"));
  require(!plugin.factory().registerType<PluginButton>("RunTool"));
  require(plugin.load(R"({"children":[{"type":"RunTool","id":"run","text":"Go"},{"id":"message","text":"Ready"}],"connections":[["run","clicked","message","setText"]]})", diagnostics));
  require(dynamic_cast<PluginButton*>(plugin.widget("run")) != nullptr);
  require(plugin.handleEvent({.type = KeyTab}));
  require(plugin.handleEvent({.type = KeySpace}));
  require(plugin.value("message") == "Go");
  JsonLayout form;
  form.setGeometry({20, 40, 440, 260});
  std::vector<JsonLayoutEvent> actions;
  form.action.connect([&](const auto& event) { actions.push_back(event); });

  constexpr auto source = R"([
    "Profile",
    {"type":"LineEdit","id":"name","placeholder":"Your name"},
    {"type":"HBox","children":[
      {"type":"CheckBox","id":"enabled","checked":true,"text":"Enabled"},
      {"type":"PushButton","id":"save","text":"Save","action":"apply"}
    ]},
    {"type":"Slider","id":"volume","value":42},
    {"type":"PushButton","id":"locked","enabled":false,"text":"Locked"}
  ])";
  require(form.load(source, diagnostics));
  require(!diagnostics.hasErrors());
  auto* name = dynamic_cast<LineEdit*>(form.widget("name"));
  auto* save = dynamic_cast<PushButton*>(form.widget("save"));
  require(name && save && name->placeholderText() == "Your name");
  require(save->geometry().x > form.widget("enabled")->geometry().x);
  require(form.value("enabled") == "true" && form.value("volume") == "42");
  require(form.setValue("name", "Ana") && name->text() == "Ana");
  require(!form.setValue("volume", "nan") && !form.setValue("volume", "5px"));
  require(!form.setValue("enabled", "maybe") && !form.setValue("missing", "1"));
  require(actions.empty());

  auto send = [&](render::InputEventType type, Vec2 point = {}) { return form.handleEvent({.type = type, .x = point.x, .y = point.y, .button = 1}); };
  require(send(KeyTab) && FocusChain(form).current() == name);
  require(form.handleEvent({.type = TextInput, .text = "é"}));
  require(actions.back().id == "name" && actions.back().action == "textChanged" && actions.back().value == "Anaé");
  require(send(KeyBackspace) && form.value("name") == "Ana");
  require(send(KeyTab) && send(KeySpace));
  require(actions.back().id == "enabled" && actions.back().action == "toggled" && actions.back().value == "false");
  require(send(KeyTab) && send(KeyEnter));
  require(actions.back().id == "save" && actions.back().action == "apply");
  require(send(KeyTab) && send(KeyRight));
  require(actions.back().value == "43" && actions.back().action == "valueChanged");
  require(send(KeyTab) && name->isFocused());

  const auto count = actions.size();
  const auto rect = save->geometry();
  const Vec2 point{rect.x + 2, rect.y + 2};
  require(!form.isCanvas() && form.childCount() == 5);
  require(form.indexAt(point) == 2 && form.widgetAt(point) == save);
  require(send(MouseDown, point) && save->isPressed());
  require(send(MouseUp) && !save->isPressed() && actions.size() == count);
  require(send(MouseDown, point) && send(MouseUp, point));
  require(actions.size() == count + 1 && actions.back().action == "apply");

  render::RendererConfig config;
  config.backend = render::BackendType::Null;
  render::Renderer renderer(config);
  const auto theme = Theme::glacier();
  renderer.beginFrame(theme);
  form.render(renderer, theme);
  require(!renderer.drawList().vertices.empty());
  renderer.endFrame();

  for (const auto* invalid : {"{", "42", R"([{"id":"x"},{"id":"x"}])", R"({"type":"BadWidget"})", R"({"type":"Label","text":2})", R"({"children":[1]})", R"({"type":"Slider","min":5,"max":1})",
                              R"({"type":"PushButton","children":[]})", R"({"enabled":null})"}) {
    diagnostics.clear();
    require(!form.load(invalid, diagnostics));
    require(diagnostics.hasErrors() && form.widget("save") == save && form.value("name") == "Ana");
  }
  constexpr auto manual = R"([
    {"type":"PushButton","id":"back","x":10,"y":20,"width":140,"height":40},
    {"type":"PushButton","id":"front","x":50,"y":25,"text":"Save"},
    {"type":"PushButton","x":50,"y":25,"visible":false}
  ])";
  require(form.load(manual, diagnostics) && form.isCanvas());
  require(form.childCount() == 3 && !form.childAt(-1) && !form.childAt(3));
  require(form.childAt(0)->geometry() == Rect{30, 60, 140, 40});
  require(form.childAt(1)->geometry().width == form.childAt(1)->sizeHint().width);
  require(form.indexAt({0, 0}) == -1 && form.indexAt({31, 61}) == 0);
  const Vec2 overlap{75, 70};
  require(form.indexAt(overlap) == 1 && form.widgetAt(overlap) == form.widget("front"));
  send(MouseMove, overlap);
  require(!form.childAt(0)->isHovered() && form.childAt(1)->isHovered());
  require(send(MouseDown, overlap) && send(MouseUp, overlap));
  require(actions.back().id == "front");
  form.setGeometry({50, 60, 380, 200});
  require(form.childAt(0)->geometry() == Rect{60, 80, 140, 40});
  require(form.load(R"({"type":"GroupBox","children":[{"type":"Canvas","x":10,"y":5,"children":[{"text":"Nested","x":2,"y":3}]}]})", diagnostics));
  require(form.isCanvas() && form.childAt(0)->geometry().y == form.rootWidget()->contentsRect().y + 5);
  require(form.widgetAt({63, form.rootWidget()->contentsRect().y + 9}) == form.childAt(0)->children().front().get());
  require(!form.load(R"([{"x":"bad"}])", diagnostics));
  constexpr auto connected = R"({
    "children":[
      {"type":"PushButton","id":"run","text":"Run","action":"old"},
      {"type":"CheckBox","id":"check"},
      {"type":"LineEdit","id":"field","action":"typed"},
      {"text":"Status","id":"status"},
      {"type":"ProgressBar","id":"progress"}
    ],
    "connections":[
      ["run","clicked","check","toggle"],
      ["run","clicked","progress","setValue",75],
      ["run","clicked","","start","payload"],
      ["check","toggled","run","setEnabled"],
      ["field","textChanged","status","setText"],
      ["field","textChanged","field","clear"]
    ]
  })";
  require(form.load(connected, diagnostics) && !form.isCanvas());
  const auto before = actions.size();
  require(send(KeyTab) && send(KeyEnter));
  require(form.value("check") == "true" && form.value("progress") == "75");
  require(actions.size() == before + 1 && actions.back().action == "start" && actions.back().value == "payload");
  require(send(KeyTab) && send(KeySpace) && !form.widget("run")->isEnabled());
  require(send(KeyTab) && form.handleEvent({.type = TextInput, .text = "ready"}));
  require(form.value("status") == "ready" && form.value("field").empty());
  require(actions.back().action == "typed" && actions.back().value == "ready");
  auto* oldRoot = form.rootWidget();
  for (auto invalid : {R"({"connections":[[]]})", R"({"connections":[["missing","clicked","","go"]]})", R"({"children":[{"type":"PushButton","id":"a"}],"connections":[["a","invalid","","go"]]})",
                       R"({"children":[{"type":"PushButton","id":"a"}],"connections":[["a","clicked","a","setChecked"]]})",
                       R"({"children":[{"type":"PushButton","id":"a"}],"connections":[["a","clicked","absent","show"]]})",
                       R"({"children":[{"type":"PushButton","id":"a"}],"connections":[["a","clicked","","go",{}]]})"}) {
    diagnostics.clear();
    require(!form.load(invalid, diagnostics));
    require(diagnostics.hasErrors() && form.rootWidget() == oldRoot);
  }
  // A deeply nested form must measure each child once per ancestor, not once per axis.
  const std::string nested = std::string(24, '[') + R"("Nested")" + std::string(24, ']');
  require(form.load(nested, diagnostics));
  require(form.minimumSizeHint().width >= 24 * 16);
  const std::string deep = std::string(40, '[') + std::string(40, ']');
  require(!form.load(deep, diagnostics));
  require(form.load(R"({"children":[{"type":"RadioButton","id":"left","checked":true},{"type":"RadioButton","id":"right"}]})", diagnostics));
  require(form.widget("save") == nullptr);
  require(form.setValue("right", "true") && form.value("left") == "false");
  require(form.load(R"({"type":"PushButton","text":"Next"})", diagnostics));
  form.action.connect([&](const auto& event) {
    require(event.id.empty() && event.action == "clicked");
    require(form.load(R"(["Finished"])", diagnostics));
  });
  require(send(KeyTab) && send(KeySpace));
  require(!send(KeyTab));
  return 0;
}
