#include "BADGE.hpp"
#include "DIALS.hpp"
#include "FILE_TEXT.hpp"
#include "glacier/core/DiagnosticBag.hpp"
#include "glacier/core/Resource.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/display/MultiLineLabel.hpp"
#include "glacier/widgets/input/Dial.hpp"
#include "glacier/widgets/input/DialStyle.hpp"
#include "glacier/widgets/input/TextEdit.hpp"
#include "GlacierWidgets.hpp"
#include "NOTES.hpp"
#include "TRISTATE.hpp"
#include "WORKSPACE.hpp"
#include <cstdint>
#include <filesystem>

#if GLACIER_DEV_LAYOUTS
#include "BINDINGS.hpp"
#include "VOLUME.hpp"
#endif

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <source_location>
#include <string>
#include <string_view>
#include <vector>

namespace {

// Compressed "Linked" and empty fixtures for configurations without grc.
constexpr std::array<std::uint8_t, 14> gkLinked{120, 156, 243, 201, 204, 203, 78, 77, 1, 0, 8, 2, 2, 88};
constexpr std::array<std::uint8_t, 8> gkEmpty{120, 156, 3, 0, 0, 0, 0, 1};
constexpr std::array gkEntries{
    glacier::Resource::Entry{.path = ":/layout/caption", .compressed = gkLinked, .size = 6},
    glacier::Resource::Entry{.path = ":/layout/empty", .compressed = gkEmpty, .size = 0},
};

void require(bool passed, std::source_location location = std::source_location::current()) {
  if (!passed) {
    std::fprintf(stderr, "Compiled layout check failed at %s:%u\n", location.file_name(), location.line());
    std::exit(EXIT_FAILURE);
  }
}

namespace fs = std::filesystem;

void exerciseNotes(glacier::JsonLayout& form) {
  using enum glacier::render::InputEventType;

  form.setGeometry({.x = 0, .y = 0, .width = 240, .height = 160});
  const auto* label = dynamic_cast<glacier::MultiLineLabel*>(form.widget("terms"));
  const auto* edit = dynamic_cast<glacier::TextEdit*>(form.widget("notes"));
  require(label != nullptr && label->isScrollable() && label->wordWrap());
  require(edit != nullptr && !edit->wordWrap() && edit->text() == "first" && edit->placeholderText() == "Enter notes");
  const auto bounds = label->geometry();
  form.handleEvent({.type = MouseMove, .x = bounds.x + 10, .y = bounds.y + 10});
  require(form.handleEvent({.type = MouseWheel, .y = -1}) && label->firstVisibleLine() > 0);
  require(form.handleEvent({.type = KeyTab}) && label->isFocused());
  require(form.handleEvent({.type = KeyHome}) && label->firstVisibleLine() == 0);
  require(form.handleEvent({.type = KeyTab}) && edit->isFocused());
  require(form.handleEvent({.type = KeyEnd}));
  require(form.handleEvent({.type = KeyEnter}));
  require(form.handleEvent({.type = TextInput, .text = "two"}));
  require(edit->text() == "first\ntwo");
  require(form.handleEvent({.type = KeyUndo}) && edit->text() == "first\n");
  require(form.handleEvent({.type = KeyRedo}) && edit->text() == "first\ntwo");
  const auto area = edit->geometry();
  require(form.handleEvent({.type = MouseDown, .x = area.x + 9, .y = area.y + 12, .button = 1}));
  require(form.handleEvent({.type = MouseMove, .x = area.right() - 9, .y = area.y + 12, .leftButtonHeld = true}));
  require(form.handleEvent({.type = MouseUp, .x = area.right() - 9, .y = area.y + 12, .button = 1}));
  require(edit->selectedText() == "first");
}

void compareTrees(const glacier::Widget* runtime, const glacier::Widget* compiled) {
  require(runtime && compiled);
  require(runtime->styleType() == compiled->styleType());
  require(runtime->objectName() == compiled->objectName());
  require(runtime->toolTip() == compiled->toolTip());
  require(runtime->geometry() == compiled->geometry());
  require(runtime->tabIndex() == compiled->tabIndex() && runtime->tabStop() == compiled->tabStop());
  require(runtime->isEnabled() == compiled->isEnabled() && runtime->isVisible() == compiled->isVisible());
  require(runtime->children().size() == compiled->children().size());
  for (size_t i = 0; i < runtime->children().size(); ++i) {
    compareTrees(dynamic_cast<const glacier::Widget*>(runtime->children()[i].get()), dynamic_cast<const glacier::Widget*>(compiled->children()[i].get()));
  }
}

std::vector<glacier::JsonLayoutEvent> exercise(glacier::JsonLayout& form) {
  using enum glacier::render::InputEventType;
  require(form.isCanvas() && form.childCount() == 7 && form.connections().size() == 2);
  require(form.childAt(2) == form.widget("name"));
  require(form.childAt(6)->children().size() == 3);
  require(form.childAt(6)->geometry() == glacier::Rect{76, 368, 766, 56});
  require(form.value("name") == "Winter garden" && form.value("heading") == "Winter garden");
  require(form.value("auto") == "false" && form.value("interval") == "40");

  std::vector<glacier::JsonLayoutEvent> events;
  auto connection = form.action.connectScoped([&](const glacier::JsonLayoutEvent& event) {
    events.push_back(event);
  });

  require(form.setValue("name", "Garden") && events.empty());
  const auto label = form.childAt(1)->geometry();
  require(form.handleEvent({.type = MouseDown, .x = label.x + 1, .y = label.y + 1, .button = 1}));
  require(form.widget("name")->isFocused());
  require(form.handleEvent({.type = TextInput, .text = "s"}));
  require(form.value("name") == "Gardens" && form.value("heading") == "Gardens");
  require(form.handleEvent({.type = KeyTab}) && form.widget("auto")->isFocused());
  for (bool checked : {true, false, true}) {
    require(form.handleEvent({.type = KeySpace}));
    require(form.value("auto") == (checked ? "true" : "false"));
    require(form.widget("interval")->isEnabled() == checked);
  }

  require(form.handleEvent({.type = KeyTab}) && form.widget("interval")->isFocused());
  require(form.handleEvent({.type = KeyRight}) && form.value("interval") == "41");

  auto* more = form.widget("more");
  require(more);
  const auto bounds = more->geometry();
  const glacier::Vec2 point{bounds.x + 4, bounds.y + 4};
  require(form.indexAt(point) == 6 && form.widgetAt(point) == more);
  const auto count = events.size();
  for (auto type : {MouseDown, MouseUp}) {
    require(form.handleEvent({.type = type, .x = point.x, .y = point.y, .button = 1}));
  }

  require(events.size() == count + 1 && events.back().id == "more" && events.back().action == "clicked");
  return events;
}

std::string readJson(const fs::path& path) {
  std::ifstream file(path, std::ios::binary);
  require(file.is_open());
  const std::string json(std::istreambuf_iterator<char>(file), {});
  require(!file.bad() && !json.empty());
  return json;
}

void checkFileText(const fs::path& directory) {
  const auto source = readJson(directory / "FileText.ui.json");
  const auto contents = readJson(directory / "FileText.txt");
  const auto& definition = glacier::generated::gkFileText;
  require(definition.root.textFromFile && definition.root.text == "FileText.txt" && definition.root.translatable);
  glacier::DiagnosticBag errors(glacier::DiagnosticBag::Sink{});
  glacier::DiagnosticBag diagnostics(glacier::DiagnosticBag::Sink{});
  glacier::JsonLayout compiled;
  glacier::JsonLayout interpreted;
  require(!compiled.load(definition, errors));
  require(!interpreted.load(source, errors));
  require(compiled.factory().setTextDirectory(directory));
  require(interpreted.factory().setTextDirectory(directory));
  require(!interpreted.load(R"({"textFromFile":true})", errors));
  require(!interpreted.load(R"({"textFromFile":"yes","text":"FileText.txt"})", errors));
  require(!compiled.load(glacier::LayoutDefinition{.root = {.text = "../outside.txt", .textFromFile = true}}, errors));
  glacier::JsonLayout plugin;
  plugin.factory().importNative(compiled.factory());
  require(plugin.factory().textDirectory().empty() && !plugin.load(source, errors));
  require(compiled.load(definition, diagnostics) && interpreted.load(source, diagnostics));
  require(compiled.value("caption") == contents && interpreted.value("caption") == contents);
  compareTrees(interpreted.rootWidget(), compiled.rootWidget());
  glacier::translations().setPseudoTranslationEnabled(true);
  require(compiled.value("caption") == glacier::tr(contents) && interpreted.value("caption") == glacier::tr(contents));
  require(compiled.value("caption") != glacier::tr("FileText.txt"));
  glacier::translations().setPseudoTranslationEnabled(false);
  require(compiled.value("caption") == contents && interpreted.value("caption") == contents);

#if GLACIER_DEV_LAYOUTS
  const auto json = definition.toJson();
  require(json.contains(R"("textFromFile": true)") && json.contains(R"("text": "FileText.txt")"));
  require(!json.contains("A linked caption"));
  require(interpreted.load(json, diagnostics) && interpreted.value("caption") == contents);
#endif

  constexpr auto editors = R"([
    {"type":"MultiLineLabel","id":"terms","textFromFile":true,"text":"FileText.txt"},
    {"type":"TextEdit","id":"notes","textFromFile":true,"text":"FileText.txt"},
    {"id":"literal","textFromFile":false,"text":"FileText.txt"}
  ])";
  require(interpreted.load(editors, diagnostics));
  require(interpreted.value("terms") == contents && interpreted.value("notes") == contents);
  require(interpreted.value("literal") == "FileText.txt");

  const auto* original = compiled.rootWidget();
  require(!compiled.factory().setTextDirectory(directory / "FileText.txt"));
  require(compiled.factory().textDirectory().empty() && !compiled.load(definition, errors));
  require(compiled.rootWidget() == original && compiled.value("caption") == contents);
  require(interpreted.factory().setTextDirectory({}) && !interpreted.load(source, errors));

  require(glacier::Resource::mount(gkEntries) && !glacier::Resource::read(":/layout/caption", 5));
  require(compiled.load(glacier::LayoutDefinition{.root = {.id = "caption", .text = ":/layout/caption", .textFromFile = true}}, diagnostics));
  require(compiled.value("caption") == "Linked");
  require(!compiled.load(R"({"text":":/layout/missing","textFromFile":true})", errors));
  require(compiled.value("caption") == "Linked");
  require(compiled.load(R"({"id":"caption","text":":/layout/empty","textFromFile":true})", diagnostics));
  require(compiled.widget("caption") != nullptr && compiled.value("caption").empty());

  require(compiled.registerLayout("Caption", R"({"id":"control","text":"missing.txt","textFromFile":true})", diagnostics));
  require(!compiled.load(R"({"type":"Caption","id":"outer"})", errors));
  require(compiled.load(R"({"type":"Caption","id":"outer","text":"Inline"})", diagnostics));
  require(compiled.value("outer") == "Inline" && compiled.value("outer.control") == "Inline");
  require(compiled.load(R"({"type":"Caption","id":"outer","text":":/layout/empty","textFromFile":true})", diagnostics));
  require(compiled.widget("outer.control") != nullptr && compiled.value("outer").empty());
  require(compiled.load(R"({"type":"Caption","id":"outer","text":":/layout/caption","textFromFile":true,"translatable":true})", diagnostics));
  glacier::translations().setPseudoTranslationEnabled(true);
  require(compiled.value("outer") == glacier::tr("Linked"));
  glacier::translations().setPseudoTranslationEnabled(false);
  require(compiled.value("outer") == "Linked");
}

void exerciseWidgets(glacier::JsonLayout& form, glacier::DiagnosticBag& diagnostics) {
  using enum glacier::render::InputEventType;
  require(glacier::generated::registerWidgets(form.factory()));
  form.setGeometry({0, 0, 480, 300});
  require(form.load(R"([
    {"type":"CustomLabel","id":"title","text":"Awards"},
    {"type":"Badge","id":"first","text":"Gold","action":"award"},
    {"type":"Badge","id":"second"}
  ])",
                    diagnostics));
  require(form.childCount() == 3);
  auto* title = dynamic_cast<demo::CustomLabel*>(form.widget("title"));
  require(title && title->text() == "Awards");
  require(form.value("first.caption") == "Badge" && form.value("second.caption") == "Badge");
  require(form.widget("first.control") && form.widget("second.control"));
  const auto* control = dynamic_cast<const glacier::PushButton*>(form.widget("first.control"));
  require(control && control->horizontalTextAlignment() == glacier::Alignment::Leading && control->verticalTextAlignment() == glacier::Alignment::Leading);
  require(control->geometry().size() == glacier::Size{110, 42});
  require(form.widget("first.control") != form.widget("second.control"));
  require(form.value("first") == "Gold" && form.value("second") == "Default");
  require(form.setValue("second", "Silver"));
  require(form.value("first") == "Gold" && form.value("second") == "Silver");

  std::vector<glacier::JsonLayoutEvent> events;
  auto connection = form.action.connectScoped([&](const glacier::JsonLayoutEvent& event) {
    events.push_back(event);
  });

  require(form.handleEvent({.type = KeyTab}) && form.widget("first.control")->isFocused());
  require(form.handleEvent({.type = KeyEnter}));
  require(events.size() == 1 && events.front().id == "first" && events.front().action == "award" && events.front().value == "Gold");
  require(form.handleEvent({.type = KeyTab}) && form.widget("second.control")->isFocused());
  require(form.handleEvent({.type = KeyEnter}));
  require(events.size() == 2 && events.back().id == "second" && events.back().action == "clicked" && events.back().value == "Silver");
}

void checkCustomWidgets(std::string_view badge) {
  glacier::DiagnosticBag diagnostics(glacier::DiagnosticBag::Sink{});
  const auto& caption = glacier::generated::gkBadge.root.children.front();
  require(caption.type == "CustomLabel" && caption.baseClass == "Label");
  glacier::JsonLayout preview;
  require(preview.load(glacier::generated::gkBadge, diagnostics));
  require(preview.widget("caption")->styleType() == "Label" && preview.value("caption") == "Badge");
  require(preview.load(badge, diagnostics));
  require(preview.widget("caption")->styleType() == "Label" && preview.value("caption") == "Badge");
  require(glacier::generated::registerWidgets(preview.factory()));
  require(preview.load(badge, diagnostics));
  require(dynamic_cast<demo::CustomLabel*>(preview.widget("caption")) && preview.value("caption") == "Badge");
  require(preview.load(glacier::generated::gkBadge, diagnostics));
  require(dynamic_cast<demo::CustomLabel*>(preview.widget("caption")) && preview.value("caption") == "Badge");
  glacier::JsonLayout runtime;
  require(runtime.registerLayout("Badge", badge, diagnostics));
  glacier::JsonLayout compiled;
  require(compiled.registerLayout("Badge", glacier::generated::gkBadge, diagnostics));
  exerciseWidgets(runtime, diagnostics);
  exerciseWidgets(compiled, diagnostics);
  compareTrees(runtime.rootWidget(), compiled.rootWidget());
  glacier::translations().setPseudoTranslationEnabled(true);
  require(runtime.value("first.caption") == glacier::tr("Badge") && compiled.value("first.caption") == glacier::tr("Badge"));
  require(compiled.value("second") == "Silver");
  glacier::translations().setPseudoTranslationEnabled(false);
  require(compiled.value("first.caption") == "Badge");

  glacier::DiagnosticBag errors(glacier::DiagnosticBag::Sink{});
  require(!runtime.registerLayout("Badge", badge, errors));
  require(!runtime.registerLayout("Invalid", "{", errors));
  require(!runtime.registerLayout("Label", badge, errors));
  require(runtime.registerLayout("Recursive", R"([{"type":"Recursive"}])", errors));
  auto* previous = runtime.rootWidget();
  require(!runtime.load(R"([{"type":"Recursive"}])", errors));
  require(runtime.rootWidget() == previous && runtime.value("second") == "Silver");
}

template <class T>
concept HasLayoutJson = requires(const T& layout) { layout.toJson(); };
static_assert(HasLayoutJson<glacier::LayoutDefinition> == bool(GLACIER_DEV_LAYOUTS));

#if GLACIER_DEV_LAYOUTS
void reconstruct() {
  // No JSON input or resource mount. All inputs are C++ definitions in this image.
  glacier::DiagnosticBag diagnostics(glacier::DiagnosticBag::Sink{});
  for (const auto* definition : {&glacier::generated::gkWorkspace, &glacier::generated::gkTristate, &glacier::generated::gkDials, &glacier::generated::gkBindings, &glacier::generated::gkVolume}) {
    glacier::JsonLayout restored;
    glacier::JsonLayout compiled;
    restored.setGeometry({20, 40, 960, 520});
    compiled.setGeometry(restored.geometry());
    require(restored.load(definition->toJson(), diagnostics));
    require(compiled.load(*definition, diagnostics));
    compareTrees(restored.rootWidget(), compiled.rootWidget());
    require(std::ranges::equal(restored.connections(), compiled.connections(), [](const auto& a, const auto& b) {
      return a.sender == b.sender && a.signal == b.signal && a.receiver == b.receiver && a.slot == b.slot && a.value == b.value;
    }));
    if (definition == &glacier::generated::gkWorkspace) {
      const auto expected = exercise(compiled);
      const auto actual = exercise(restored);
      require(std::ranges::equal(expected, actual, [](const auto& a, const auto& b) {
        return a.id == b.id && a.action == b.action && a.value == b.value;
      }));
    }
  }

  checkCustomWidgets(glacier::generated::gkBadge.toJson());
  const glacier::LayoutDefinition overrides{
      .root = {.type = "Grid",
               .columns = 2,
               .spacing = 0,
               .padding = 4,
               .children = {{.text = ""},
                            {.type = "DoubleSpinBox", .id = "level", .minimum = -2, .maximum = 2, .step = .1f, .value = 0},
                            {.type = "CheckBox", .id = "box", .text = "日本語", .checked = false, .tristate = false, .enabled = false, .visible = false, .tabStop = false, .tabIndex = 0, .stretch = 0},
                            {.type = "PushButton", .id = "reset", .text = "Reset"}}},
      .connections = {{"reset", "clicked", "level", "setValue", "1.5"}, {"reset", "clicked", "", "notify", ""}}};
  const auto json = overrides.toJson();
  require(json.find("\"type\"") < json.find("\"children\""));
  require(json.find("\"children\"") < json.find("\"connections\""));
  require(json.find("\"min\"") < json.find("\"max\""));
  require(json.contains("\"min\": -2,") && json.contains("\"max\": 2,") && json.contains("\"step\": 0.1,"));
  require(json.contains("\"checked\": false") && json.contains("\"tabStop\": false") && json.contains("\"stretch\": 0"));
  require(!json.contains("\"readOnly\"") && !json.contains("\"translatable\""));
  glacier::JsonLayout restored;
  require(restored.load(json, diagnostics));
  require(restored.connections()[0].value == "1.5" && restored.connections()[1].value == "");
  require(restored.childAt(0)->styleType() == "Label");
  require(restored.widget("box")->tabIndex() == 0 && !restored.widget("box")->isVisible());
  require(glacier::LayoutDefinition{.root = {.text = ""}}.toJson() == "\"\"");
  require(glacier::LayoutDefinition{.root = {.width = -1}}.toJson().empty());
}
#endif

void benchmark(auto reloadJson, auto reloadCompiled) {
  for (int i = 0; i < 10; ++i) {
    reloadJson();
    reloadCompiled();
  }

  auto measure = [](auto reload) {
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    reload();
    return std::chrono::duration<double, std::micro>(Clock::now() - start).count();
  };

  constexpr size_t samples = 201;
  std::array<double, samples> json{};
  std::array<double, samples> compiled{};
  for (size_t i = 0; i < samples; ++i) {
    if (i % 2 == 0) {
      json[i] = measure(reloadJson);
    }

    compiled[i] = measure(reloadCompiled);
    if (i % 2 != 0) {
      json[i] = measure(reloadJson);
    }
  }

  std::ranges::sort(json);
  std::ranges::sort(compiled);
  std::printf("Workspace warm reload median (%zu samples) JSON %.2f us, compiled %.2f us\n", samples, json[samples / 2], compiled[samples / 2]);
}
} // namespace

int main(int argc, char** argv) {
#if GLACIER_DEV_LAYOUTS
  reconstruct();
  if (argc == 2 && std::string_view(argv[1]) == "--reconstruct") {
    return EXIT_SUCCESS;
  }
#endif
  if (argc != 3 && !(argc == 4 && std::string_view(argv[3]) == "--benchmark")) {
    std::fprintf(stderr, "Usage: %s Workspace.json Badge.widget.json [--benchmark]\n", argv[0]);
    return EXIT_FAILURE;
  }

  checkFileText(fs::path(argv[2]).parent_path());
  checkCustomWidgets(readJson(argv[2]));
  glacier::JsonLayout compiled;
  compiled.setGeometry({0, 0, 320, 140});
  glacier::DiagnosticBag diagnostics(glacier::DiagnosticBag::Sink{});
  require(compiled.load(glacier::generated::gkDials, diagnostics));
  for (const auto name : glacier::gkDialStyleNames) {
    const auto* dial = dynamic_cast<glacier::Dial*>(compiled.widget(name));
    require(dial && dial->dialStyle() == glacier::dialStyleFromName(name) && dial->value() == 73);
  }

  {
    const auto path = fs::path(argv[2]).parent_path() / "Notes.ui.json";
    glacier::JsonLayout notes;
    require(notes.load(readJson(path), diagnostics));
    require(compiled.load(glacier::generated::gkNotes, diagnostics));
    exerciseNotes(notes);
    exerciseNotes(compiled);
    compareTrees(notes.rootWidget(), compiled.rootWidget());
  }

  require(compiled.load(glacier::generated::gkTristate, diagnostics));
  require(compiled.value("source") == "partial" && compiled.value("target") == "false");
  require(compiled.setValue("source", "false"));
  require(compiled.handleEvent({.type = glacier::render::InputEventType::KeyTab}));
  require(compiled.handleEvent({.type = glacier::render::InputEventType::KeySpace}));
  require(compiled.value("source") == "partial" && compiled.value("target") == "partial");
  const auto json = readJson(argv[1]);
  glacier::JsonLayout runtime;
  auto reloadJson = [&] {
    require(runtime.load(json, diagnostics));
  };

  auto reloadCompiled = [&] {
    require(compiled.load(glacier::generated::gkWorkspace, diagnostics));
  };

  for (int pass = 0; pass < 2; ++pass) {
    runtime.setGeometry({20, 40, 960, 520});
    compiled.setGeometry(runtime.geometry());
    reloadJson();
    reloadCompiled();
    compareTrees(runtime.rootWidget(), compiled.rootWidget());
    const auto expected = exercise(runtime);
    const auto actual = exercise(compiled);
    require(std::ranges::equal(expected, actual, [](const auto& a, const auto& b) {
      return a.id == b.id && a.action == b.action && a.value == b.value;
    }));
    runtime.setGeometry({11, 23, 1200, 666});
    compiled.setGeometry(runtime.geometry());
    compareTrees(runtime.rootWidget(), compiled.rootWidget());
  }

  if (argc == 4) {
    benchmark(reloadJson, reloadCompiled);
  }
}
