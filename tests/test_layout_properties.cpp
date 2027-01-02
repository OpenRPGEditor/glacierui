#include "glacier/core/DiagnosticBag.hpp"
#include "glacier/core/Resource.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/containers/LayoutDefinition.hpp"
#include "glacier/widgets/containers/LayoutEditor.hpp"
#include "glacier/widgets/containers/LayoutProperties.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <source_location>
#include <string>
#include <string_view>
#include <system_error>

namespace {
namespace fs = std::filesystem;
constexpr std::size_t gkMaxTextSize = 1024UZ * 1024UZ;

// Compressed "Linked" fixture for configurations without grc.
constexpr std::array<std::uint8_t, 14> gkLinked{120, 156, 243, 201, 204, 203, 78, 77, 1, 0, 8, 2, 2, 88};
constexpr std::array gkEntries{glacier::Resource::Entry{.path = ":/inspector/caption", .compressed = gkLinked, .size = 6}};

void require(bool condition, std::source_location line = std::source_location::current()) {
  if (!condition) {
    std::fprintf(stderr, "Layout inspector check failed on line %u\n", line.line());
    std::exit(EXIT_FAILURE);
  }
}

std::string readFile(const fs::path& file) {
  std::ifstream input(file, std::ios::binary);
  require(input.is_open());
  return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

void checkFileEdits() {
  using enum glacier::render::InputEventType;
  std::error_code error;
  const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
  const auto root = fs::canonical(".", error) / ("layout-text-" + std::to_string(stamp));
  const auto forms = root / "forms";
  const auto words = forms / "words";
  const auto layout = forms / "demo.ui.json";
  const auto file = words / "caption.txt";
  const auto outside = root / "private.txt";
  require(!error && fs::create_directories(words, error));
  std::ofstream(outside, std::ios::binary) << "private";
  std::ofstream(file, std::ios::binary) << "existing";

  glacier::LayoutEditor editor;
  editor.setGeometry({.x = 0, .y = 0, .width = 1080, .height = 620});
  editor.setDesignMode(true);
  glacier::LayoutProperties properties(editor);
  properties.setGeometry({.x = 1100, .y = 0, .width = 300, .height = 720});
  const auto select = [&](const glacier::Widget* control) {
    require(control != nullptr);
    const auto center = glacier::util::rectCenter(control->geometry());
    for (const auto type : {MouseDown, MouseUp}) {
      require(editor.handleEvent({.type = type, .x = center.x, .y = center.y, .button = 1}));
    }

    require(!editor.selectedPath().empty());
  };

  const auto toggle = [&](std::string_view key) {
    const auto bounds = properties.propertyRect(key);
    require(bounds.width > 0 && properties.handleEvent({.type = MouseDown, .x = bounds.right() - 50, .y = bounds.y + 10, .button = 1}));
  };

  constexpr auto original = R"([{"type":"HBox","children":[{"id":"label","text":"Original","translatable":true},{"type":"Slider","id":"level"}]}])";
  require(editor.setSource(original));
  select(editor.preview().widget("level"));
  require(!editor.selectedText() && properties.propertyRect("textFromFile").width == 0);
  select(editor.preview().widget("label"));
  const auto selected = editor.selectedPath();
  require(selected.size() == 2 && editor.selectedText() == "Original");
  require(!editor.promoteText(file, true) && readFile(file) == "existing");
  require(editor.save(layout) && editor.preview().factory().textDirectory() == forms);
  require(!editor.promoteText(layout, true) && !editor.promoteText(outside, true));
  require(!editor.promoteText("../private.txt", true) && !editor.promoteText("words/../new.txt"));
  require(!editor.promoteText(words, true) && !editor.promoteText("missing/file.txt"));
  require(!editor.promoteText(file) && readFile(file) == "existing" && readFile(layout) == original);
  require(editor.source() == original && editor.selectedPath() == selected && !editor.canUndo());

  fs::create_hard_link(layout, words / "alias", error);
  if (!error) {
    require(!editor.promoteText("words/alias", true) && readFile(layout) == original);
  }

  fs::create_symlink(outside, forms / "alias.txt", error);
  if (!error) {
    require(!editor.promoteText("alias.txt", true) && readFile(outside) == "private");
    require(!editor.replaceSelection(R"([{"type":"HBox","children":[{"text":"alias.txt","textFromFile":true}]}])"));
  }

  fs::create_directory_symlink(root, forms / "escape", error);
  if (!error) {
    require(!editor.promoteText("escape/other.txt", true) && !fs::exists(root / "other.txt", error));
    require(!editor.replaceSelection(R"([{"type":"HBox","children":[{"text":"escape/private.txt","textFromFile":true}]}])"));
  }

  const std::string oversized(gkMaxTextSize + 1, 'x');
  std::ofstream(words / "large", std::ios::binary) << oversized;
  require(!editor.promoteText("words/large", true));
  glacier::JsonLayout interpreted;
  glacier::DiagnosticBag diagnostics(glacier::DiagnosticBag::Sink{});
  require(interpreted.factory().setTextDirectory(forms));
  for (const auto& name : {"words", "words/large", "../private.txt", "words/../private.txt", "/absolute", "C:/absolute", "C:drive", "dir\\file", ":/missing"}) {
    require(!interpreted.load(glacier::LayoutDefinition{.root = {.text = name, .textFromFile = true}}, diagnostics));
  }

  // A promotion stores the literal source and the portable path. Translation
  // applies only to the preview, including after an external file edit.
  glacier::translations().setPseudoTranslationEnabled(true);
  require(editor.promoteText(file, true));
  const auto linked = std::string(editor.source());
  require(linked.contains("words/caption.txt") && !linked.contains("Original") && linked.contains("translatable"));
  require(editor.selectedTextFromFile() && editor.selectedTextPath() == file && editor.selectedPath() == selected);
  require(readFile(file) == "Original" && editor.selectedText() == "Original" && editor.preview().value("label") == glacier::tr("Original"));
  // A valid relocated reference must not mask a collision at the old location.
  require(fs::create_directories(words / "words", error));
  std::ofstream(words / "words/caption.txt", std::ios::binary) << "Nested";
  require(!editor.save(file) && readFile(file) == "Original");
  glacier::translations().setPseudoTranslationEnabled(false);
  require(!editor.promoteText(file, true));
  require(editor.undo() && editor.selectedPath() == selected && editor.source() == original && !editor.selectedTextFromFile());
  require(editor.redo() && editor.source() == linked && editor.selectedTextFromFile());
  toggle("textFromFile");
  require(!editor.selectedTextFromFile() && editor.selectedText() == "words/caption.txt");
  require(editor.undo() && editor.source() == linked && editor.canRedo());
  require(editor.saveSelectedText("First\n雪") && readFile(file) == "First\n雪");
  require(editor.selectedPath() == selected && editor.canRedo() && editor.source() == linked && editor.preview().value("label") == "First\n雪");
  require(!editor.saveSelectedText(oversized) && readFile(file) == "First\n雪");
  require(editor.saveSelectedText("") && editor.selectedText() == "" && readFile(file).empty());
  require(editor.save(layout) && readFile(layout) == linked);

  const auto copy = root / "copy";
  require(fs::create_directories(copy / "words", error));
  require(!editor.save(copy / "demo.ui.json") && !fs::exists(copy / "demo.ui.json", error));
  require(editor.selectedTextPath() == file && editor.selectedText() == "");
  std::ofstream(copy / "words/caption.txt", std::ios::binary) << "Elsewhere";
  require(editor.save(copy / "demo.ui.json") && editor.selectedText() == "Elsewhere");
  require(editor.selectedPath() == selected && editor.source() == linked && editor.preview().value("label") == "Elsewhere");
  require(editor.load(layout) && editor.preview().value("label").empty());
  select(editor.preview().widget("label"));
  require(editor.selectedText() == "" && editor.selectedTextPath() == file);
  require(editor.preview().factory().setTextDirectory(copy));
  require(editor.selectedTextPath().empty() && !editor.saveSelectedText("Wrong directory"));
  require(readFile(file).empty() && readFile(copy / "words/caption.txt") == "Elsewhere");
  require(editor.preview().factory().setTextDirectory(forms));
  require(fs::remove(file, error) && !editor.selectedText() && !editor.saveSelectedText("Lost"));
  require(!fs::exists(file, error));
  require(!editor.setSource(linked) && editor.preview().factory().textDirectory().empty());

  // A single shorthand label is promoted without introducing a children array.
  require(editor.setSource(R"("Short")") && editor.save(layout));
  select(editor.preview().rootWidget());
  require(editor.promoteText("words/new.txt") && editor.selectedTextPath() == words / "new.txt");
  require(readFile(words / "new.txt") == "Short" && !editor.source().contains("children"));
  require(editor.undo() && editor.source() == R"("Short")" && editor.selectedText() == "Short");

  require(glacier::Resource::mount(gkEntries));
  require(editor.setSource(R"({"text":":/inspector/caption","textFromFile":true})") && editor.save(layout));
  select(editor.preview().rootWidget());
  require(editor.selectedText() == "Linked" && editor.selectedTextPath().empty() && !editor.saveSelectedText("Change"));
  require(editor.selectedText() == "Linked");
  fs::remove_all(root, error);
  require(!error);
}
} // namespace

int main() {
  using enum glacier::render::InputEventType;
  checkFileEdits();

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
