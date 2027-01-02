#include "glacier/core/Device.hpp"
#include "glacier/core/DiagnosticBag.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/DisplayMetrics.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/buttons/RadioButton.hpp"
#include "glacier/widgets/containers/DevicePreview.hpp"
#include "glacier/widgets/containers/GroupBox.hpp"
#include "glacier/widgets/containers/HeaderedGroupBox.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/containers/LayoutDefinition.hpp"
#include "glacier/widgets/containers/TabWidget.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/input/Dial.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#include "glacier/widgets/views/ListWidget.hpp"
#include "glacier/widgets/views/TreeView.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <source_location>
#include <string>
#include <string_view>
#include <system_error>

namespace {
void require(bool passed, std::source_location location = std::source_location::current()) {
  if (!passed) {
    std::fprintf(stderr, "JSON layout check failed at %s:%u\n", location.file_name(), location.line());
    std::exit(EXIT_FAILURE);
  }
}

void checkDeviceLayouts() {
  glacier::DiagnosticBag diagnostics;
  glacier::JsonLayout form;
  form.setGeometry({.width = 540, .height = 320});
  const glacier::DeviceLayouts<std::string_view> layouts{
      .fallback = R"({"type":"VBox","children":[{"id":"field","type":"LineEdit"},{"id":"copy","type":"Label"}],"connections":[["field","textChanged","copy","setText"]]})",
      .tablet = R"({"type":"HBox","children":[{"id":"copy"},{"id":"field"}]})",
      .phone = R"({"type":"Grid","columns":1,"children":[{"id":"field"},{"id":"copy"}]})",
  };
  using Device = glacier::LayoutDevice;
  const glacier::DeviceVariants<int> heights{.fallback = 28, .tablet = 48, .phone = 52};
  auto metrics = glacier::render::DisplayMetrics::computeFromPlatform(1280, 800, 2560, 1600, 2, 2, glacier::render::PlatformKind::Wayland);
  require(heights.forDevice(metrics.device) == 28);
  require(form.load(layouts.forDevice(metrics.device), diagnostics));
  const auto* field = form.widget("field");
  const auto* copy = form.widget("copy");
  require(field != nullptr && copy != nullptr && field->geometry().y < copy->geometry().y);
  require(form.setValue("field", "draft"));
  metrics.device = Device::Tablet;
  require(heights.forDevice(metrics.device) == 48);
  require(form.reflow(layouts.forDevice(metrics.device), diagnostics));
  require(form.childAt(0) == copy && copy->geometry().x < field->geometry().x);
  require(form.widget("field") == field && form.value("field") == "draft");
  require(!form.reflow(R"([{"id":"copy"},{"id":"copy"}])", diagnostics));
  require(form.childAt(0) == copy && copy->geometry().x < field->geometry().x);
  diagnostics.clear();
  require(form.reflow(layouts.forDevice(Device::Phone), diagnostics));
  require(form.childAt(0) == field && field->geometry().y < copy->geometry().y);
  require(form.reflow(layouts.forDevice(Device::Desktop), diagnostics));
  require(form.value("field") == "draft");
  require(form.setValue("field", "after"));
  require(form.value("copy") == "after");
}

void checkNestedDeviceLayouts() {
  using Device = glacier::LayoutDevice;
  glacier::DiagnosticBag diagnostics;
  glacier::JsonLayout form;
  const glacier::Rect bounds{.x = 16, .y = 8, .width = 600, .height = 300};
  form.setGeometry(bounds);
  const glacier::LayoutNode search{
      .type = "HeaderedGroupBox",
      .id = "search",
      .children = {{.type = "LineEdit", .id = "query"}, {.type = "PushButton", .id = "go"}},
  };
  const glacier::LayoutNode compact{
      .type = "Grid",
      .id = "search",
      .columns = 2,
      .children = {{.id = "go"}, {.id = "query"}},
  };
  const glacier::DeviceLayouts<glacier::LayoutDefinition> layouts{
      .fallback = {.root = {.type = "VBox", .children = {search}}},
      .desktop = glacier::LayoutDefinition{.root = {.type = "HBox", .children = {compact}}},
  };
  require(form.load(layouts.fallback, diagnostics));
  auto* query = form.widget("query");
  const auto* go = form.widget("go");
  require(query != nullptr && go != nullptr);
  query->setFocused(true);
  require(form.reflow(layouts.forDevice(Device::Desktop), diagnostics));
  require(form.rootWidget()->geometry() == bounds && query->isFocused() && go->geometry().x < query->geometry().x);

  auto invalid = layouts.forDevice(Device::Desktop);
  invalid.root.children.front().columns = 0;
  require(!form.reflow(invalid, diagnostics));
  require(form.widget("query") == query && query->isFocused() && go->geometry().x < query->geometry().x);
  diagnostics.clear();
  require(form.reflow(layouts.forDevice(Device::Phone), diagnostics));
  require(query->isFocused() && query->geometry().y < go->geometry().y && form.rootWidget()->geometry() == bounds);
}

void checkFileOrientation() {
  namespace fs = std::filesystem;
  using Orientation = glacier::ViewportOrientation;
  using Metrics = glacier::render::DisplayMetrics;
  constexpr auto platform = glacier::render::PlatformKind::Wayland;
  constexpr glacier::Rect wide{.width = 800, .height = 480};
  constexpr glacier::Rect tall{.width = 480, .height = 800};
  constexpr glacier::Rect square{.width = 480, .height = 480};
  require(Metrics::computeFromPlatform(800, 480, 1600, 960, 2, 2, platform).orientation() == Orientation::Landscape);
  require(Metrics::computeFromPlatform(480, 800, 960, 1600, 2, 2, platform).orientation() == Orientation::Portrait);

  std::error_code error;
  const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
  const auto root = fs::temp_directory_path(error) / ("glacier-orientation-" + std::to_string(stamp));
  require(!error && fs::create_directory(root, error));
  const auto write = [&](std::string_view name, std::string_view source) {
    std::ofstream file(root / name);
    file << source;
    file.close();
    require(file.good());
  };

  glacier::JsonLayout form;
  glacier::DiagnosticBag diagnostics;
  require(form.factory().setTextDirectory(root));
  form.setGeometry(wide);
  write("Test.ui.json", R"([{"type":"LineEdit","id":"base"}])");
  require(form.loadFile("Test.ui.json", "android", diagnostics));
  require(form.widget("base") != nullptr);
  write("Test.android.ui.json", R"({
    "children":[{"type":"LineEdit","id":"field"},{"type":"Label","id":"copy"},{"type":"PushButton","id":"save"},{"type":"PushButton","id":"cancel","height":36}],
    "connections":[["field","textChanged","copy","setText"]]
  })");
  write("Test.horizontal.ui.json", R"({"type":"HBox","children":[{"id":"copy"},{"id":"field"},{"id":"cancel"},{"id":"save"}]})");
  write("Test.android.horizontal.ui.json", R"({"type":"HBox","children":[{"id":"field"},{"id":"copy"},{"id":"save"},{"id":"cancel"}]})");
  write("Test.vertical.ui.json", R"({"type":"VBox","children":[{"id":"copy"},{"id":"field"},{"id":"save"},{"id":"cancel"}]})");
  require(form.loadFile("Test.ui.json", "android", diagnostics, {.buttonHeight = 48.F}));
  auto* field = form.widget("field");
  const auto* copy = form.widget("copy");
  const auto* save = form.widget("save");
  const auto* cancel = form.widget("cancel");
  require(field != nullptr && copy != nullptr && save != nullptr && cancel != nullptr);
  require(form.orientation() == Orientation::Landscape && field->geometry().x < copy->geometry().x);
  require(save->geometry().height == 48.F && cancel->geometry().height == 36.F);
  field->setFocused(true);
  require(form.setValue("field", "draft"));
  form.setGeometry(square);
  require(form.orientation() == Orientation::Landscape);
  form.setGeometry(tall);
  require(form.orientation() == Orientation::Portrait && form.widget("field") == field && form.widget("copy") == copy);
  require(field->isFocused() && form.value("field") == "draft" && copy->geometry().y < field->geometry().y);
  require(form.setValue("field", "portrait") && form.value("copy") == "portrait");
  form.setGeometry(square);
  require(form.orientation() == Orientation::Portrait);
  form.setGeometry(wide);
  require(form.orientation() == Orientation::Landscape && form.widget("field") == field && form.widget("copy") == copy);
  require(field->isFocused() && form.value("field") == "portrait" && field->geometry().x < copy->geometry().x);
  require(form.setValue("field", "landscape") && form.value("copy") == "landscape");

  glacier::DevicePreview preview;
  using Device = glacier::LayoutDevice;
  const glacier::DeviceVariants<glacier::LayoutMetrics> sizes{
      .fallback = {},
      .tablet = glacier::LayoutMetrics{.buttonHeight = 48.F},
      .phone = glacier::LayoutMetrics{.buttonHeight = 52.F},
  };
  glacier::JsonLayout simulated;
  require(simulated.factory().setTextDirectory(root));
  require(preview.setProfile({.device = Device::Tablet, .platform = "android", .width = 1280, .height = 800, .density = 2.F}));
  require(preview.load(simulated, "Test.ui.json", diagnostics, sizes));
  require(simulated.geometry().width == 1280 && preview.displayMetrics().pixelWidth == 2560 && simulated.widget("save")->geometry().height == 48);
  require(simulated.setValue("field", "unsaved"));
  preview.rotate(simulated);
  require(simulated.orientation() == Orientation::Portrait && simulated.value("field") == "unsaved" && preview.displayMetrics().pixelHeight == 2560);
  require(preview.setProfile({.device = Device::Phone, .platform = "android", .width = 360, .height = 800, .density = 3.F}));
  require(!preview.setProfile({.device = Device::Tablet, .platform = "android", .width = 0, .height = 800, .density = 1.F}));
  require(preview.load(simulated, "Test.ui.json", diagnostics, sizes));
  require(simulated.geometry().width == 360 && preview.displayMetrics().pixelWidth == 1080 && simulated.widget("save")->geometry().height == 52);
  preview.rotate(simulated);
  require(simulated.orientation() == Orientation::Landscape && simulated.geometry().height == 360 && preview.displayMetrics().pixelHeight == 1080);
  require(form.widget("field") == field && field->isFocused());
  require(fs::remove(root / "Test.horizontal.ui.json", error));
  require(fs::remove(root / "Test.vertical.ui.json", error));
  preview.followWindow(Metrics::computeFromPlatform(800, 480, 1600, 960, 2, 2, platform), "linux");
  require(preview.load(simulated, "Test.ui.json", diagnostics, sizes));
  require(simulated.widget("base") != nullptr && simulated.geometry().width == 800);

  write("Test.android.horizontal.ui.json", R"({"type":"HBox","children":[{"id":"field"},{"id":"field"},{"id":"save"},{"id":"cancel"}]})");
  require(!form.loadFile("Test.ui.json", "android", diagnostics));
  require(diagnostics.hasErrors() && form.widget("field") == field && field->isFocused() && form.value("field") == "landscape");
  require(fs::remove_all(root, error) > 0 && !error);
}

void checkTabPages() {
  glacier::DiagnosticBag diagnostics;
  glacier::JsonLayout form;
  require(form.load(R"([
    {"type":"TabWidget","id":"tabs","height":32,"properties":{"pages":{"data":"Data","actor":"Actor"},"scrollButtons":false,"mouseNavigation":true,"barButtons":{"leading":"Find"},"tabButtons":{"actor":{"trailing":"Edit"}},"visibleOn":{"pick":["actor"],"save":["data","actor"]}}},
    {"id":"actor","children":["Actor settings"]},
    {"id":"data","children":["Data settings"]},
    {"type":"HBox","children":[{"type":"PushButton","id":"pick"},{"type":"PushButton","id":"save"}]}
  ])",
                    diagnostics));
  form.setGeometry({.x = 0, .y = 0, .width = 520, .height = 340});
  auto* tabs = dynamic_cast<glacier::TabWidget*>(form.widget("tabs"));
  const auto* data = form.widget("data");
  const auto* actor = form.widget("actor");
  const auto* pick = form.widget("pick");
  const auto* save = form.widget("save");
  require(pick != nullptr && save != nullptr);
  require(tabs != nullptr && data != nullptr && actor != nullptr);
  require(tabs->count() == 2 && tabs->tabText(0) == "Data" && tabs->tabText(1) == "Actor" && !tabs->scrollButtonsVisible());
  require(tabs->mouseNavigationEnabled());
  require(tabs->barButtonText(glacier::TabWidget::Side::Leading) == "Find");
  require(tabs->tabButtonText(1, glacier::TabWidget::Side::Trailing) == "Edit");
  const auto origin = glacier::util::rectCenter(tabs->tabRect(0));
  require(form.handleEvent({.type = glacier::render::InputEventType::MouseDown, .x = origin.x, .y = origin.y, .button = 5}));
  require(tabs->currentIndex() == 1 && actor->isVisible());
  require(form.handleEvent({.type = glacier::render::InputEventType::MouseDown, .x = origin.x, .y = origin.y, .button = 4}));
  require(tabs->currentIndex() == 0);
  require(!tabs->isMovable() && !tabs->tabsClosable() && !tabs->addButtonVisible());
  require(data->isVisible() && !actor->isVisible() && !pick->isVisible() && save->isVisible());
  const auto point = glacier::util::rectCenter(tabs->tabRect(1));
  require(form.handleEvent({.type = glacier::render::InputEventType::MouseDown, .x = point.x, .y = point.y, .button = 1}));
  form.handleEvent({.type = glacier::render::InputEventType::MouseUp, .x = point.x, .y = point.y, .button = 1});
  require(!data->isVisible() && actor->isVisible() && pick->isVisible() && save->isVisible());
  require(form.handleEvent({.type = glacier::render::InputEventType::KeyHome}));
  require(data->isVisible() && !actor->isVisible() && !pick->isVisible() && save->isVisible());
  require(form.handleEvent({.type = glacier::render::InputEventType::KeyRight}));
  require(!data->isVisible() && actor->isVisible() && pick->isVisible() && save->isVisible());

  for (const auto* invalid : {
           R"([{"type":"TabWidget","properties":{"pages":{"data":"Data"},"visibleOn":{"save":["missing"]}}},{"id":"data","text":"Data"},{"id":"save","text":"Save"}])",
           R"([{"type":"TabWidget","properties":{"pages":{"data":"Data"},"visibleOn":{"missing":["data"]}}},{"id":"data","text":"Data"}])",
           R"([{"type":"TabWidget","properties":{"tabs":{"a":"A"},"pages":{"data":"Data"}}},{"id":"data","text":"Data"}])",
           R"([{"type":"TabWidget","properties":{"tabs":{"":"Empty"}}}])",
           R"([{"type":"TabWidget","properties":{"pages":{"missing":"Missing"}}}])",
           R"([{"type":"TabWidget","properties":{"pages":{"data":42}}},{"id":"data","children":["Text"]}])",
           R"([{"type":"TabWidget","properties":{"pages":{"item":"One"}}},{"type":"TabWidget","properties":{"pages":{"item":"Two"}}},{"id":"item","text":"Text"}])",
       }) {
    diagnostics.clear();
    require(!form.load(invalid, diagnostics) && diagnostics.hasErrors());
    require(form.widget("tabs") == tabs && actor->isVisible());
  }

  tabs->setCurrentIndex(0);
  require(data->isVisible() && !actor->isVisible() && !pick->isVisible() && save->isVisible());
}

void checkMovingPages() {
  glacier::DiagnosticBag diagnostics;
  glacier::JsonLayout form;
  require(form.load(R"([
    {"type":"TabWidget","id":"tabs","height":32,"translatable":true,"properties":{"pages":{"first":"First","second":"Second"},"visibleOn":{"apply":["first"]},"movable":true,"closable":true,"addButton":true}},
    {"id":"first","children":["one"]},
    {"id":"second","children":["two"]},
    {"type":"PushButton","id":"apply"}
  ])",
                    diagnostics));
  form.setGeometry({.x = 0, .y = 0, .width = 520, .height = 340});
  auto* tabs = dynamic_cast<glacier::TabWidget*>(form.widget("tabs"));
  const auto* first = form.widget("first");
  const auto* second = form.widget("second");
  const auto* apply = form.widget("apply");
  require(tabs != nullptr && first != nullptr && second != nullptr && apply != nullptr);
  require(tabs->isMovable() && tabs->tabsClosable() && tabs->addButtonVisible());
  require(tabs->addNamedTab("first", "Duplicate") < 0 && tabs->addNamedTab("", "Empty") < 0);
  require(tabs->indexOfKey("") < 0 && tabs->indexOfKey("missing") < 0 && tabs->tabKey(-1).empty());
  tabs->setFocused(true);
  require(form.handleEvent({.type = glacier::render::InputEventType::KeyRight, .control = true}));
  require(tabs->currentIndex() == 1 && tabs->tabKey(1) == "first");
  require(first->isVisible() && !second->isVisible() && apply->isVisible());

  auto& translations = glacier::translations();
  const bool pseudo = translations.pseudoTranslationEnabled();
  translations.setPseudoTranslationEnabled(!pseudo);
  require(tabs->tabText(1) == glacier::tr("First") && tabs->tabText(0) == glacier::tr("Second"));
  tabs->removeTab(0);
  require(tabs->indexOfKey("first") == 0 && tabs->indexOfKey("second") < 0);
  tabs->addTab("Other");
  translations.setPseudoTranslationEnabled(pseudo);
  require(tabs->tabText(0) == glacier::tr("First") && tabs->tabText(1) == "Other");
  tabs->removeTab(0);
  require(!first->isVisible() && !second->isVisible() && !apply->isVisible());
}

void checkSharedTabs() {
  glacier::DiagnosticBag diagnostics;
  glacier::JsonLayout form;
  require(form.load(R"([
    {"type":"TabWidget","id":"categories","properties":{"tabs":{"switch":"Switches","variable":"Variables"},"visibleOn":{"value":["variable"]}}},
    {"type":"LineEdit","id":"filter"},
    {"type":"LineEdit","id":"value"}
  ])",
                    diagnostics));

  auto* tabs = dynamic_cast<glacier::TabWidget*>(form.widget("categories"));
  const auto* value = form.widget("value");
  const auto* filter = form.widget("filter");
  require(tabs != nullptr && value != nullptr && filter != nullptr);
  require(tabs->count() == 2 && tabs->tabText(0) == "Switches" && tabs->tabText(1) == "Variables");
  require(!value->isVisible() && form.setValue("filter", "Alice"));
  tabs->setCurrentIndex(1);
  require(value->isVisible() && form.widget("filter") == filter && form.value("filter") == "Alice");
  tabs->moveTab(1, 0);
  require(tabs->currentIndex() == 0 && value->isVisible());
  tabs->setCurrentIndex(1);
  require(!value->isVisible() && form.value("filter") == "Alice");
}

void checkTreePointer() {
  using enum glacier::render::InputEventType;
  glacier::DiagnosticBag diagnostics;
  glacier::JsonLayout form;
  require(form.load(R"([{"type":"TreeView","id":"tree","stretch":1}])", diagnostics));
  form.setGeometry({20, 20, 300, 230});
  auto* tree = dynamic_cast<glacier::TreeView*>(form.widget("tree"));
  require(tree);
  auto& project = tree->addRootItem("Root");
  project.children = {{"One"}, {"Two"}};
  const float x = tree->geometry().x + 72;
  const float y = tree->rowRect(1).y + 10;
  require(form.handleEvent({.type = MouseDown, .x = x, .y = y, .button = 1}));
  require(tree->selectedRow() == 1);
  tree->setDragDropEnabled(true);
  std::optional<glacier::TreeView::Drop> moved;
  tree->moveRequested.connect([&](auto target) {
    moved = target;
  });

  for (const bool cancel : {true, false}) {
    require(form.handleEvent({.type = MouseDown, .x = x, .y = y, .button = 1}));
    form.handleEvent({.type = MouseMove, .x = x, .y = y + 20, .leftButtonHeld = true});
    require(tree->isDragging());
    if (cancel) {
      require(form.handleEvent({.type = KeyEscape}));
      require(!tree->isDragging() && !moved);
    } else {
      require(form.handleEvent({.type = MouseUp, .x = x, .y = y + 20, .button = 1}));
      require(!tree->isDragging() && moved == glacier::TreeView::Drop{1, 2, glacier::TreeView::DropPosition::Into});
    }
  }
}

void checkListWidget() {
  glacier::DiagnosticBag diagnostics;
  glacier::JsonLayout form;
  form.setGeometry({0, 0, 200, 200});
  require(form.load(R"([{"type":"ListWidget","id":"files","stretch":1}])", diagnostics));
  auto* list = dynamic_cast<glacier::ListWidget*>(form.widget("files"));
  require(list && list->count() == 0 && !list->isHeaderVisible());
  list->addItem("Battle");
  list->addItem("Theme");
  int selected = -1;
  list->rowSelected.connect([&](int row) {
    selected = row;
  });

  list->setCurrentRow(1);
  require(selected == 1 && list->currentText() == "Theme");
  list->clear();
  require(list->currentRow() == -1 && list->count() == 0);
}

void checkHeaderedGroup() {
  glacier::DiagnosticBag diagnostics;
  glacier::JsonLayout form;
  form.setGeometry({0, 0, 360, 120});
  require(form.load(R"([
    {"type":"HeaderedGroupBox","id":"filter","text":"Filter","checked":false,"padding":0,"stretch":1,
     "children":[{"type":"LineEdit","id":"query","stretch":1}]},
    {"type":"HeaderedGroupBox","id":"leaf","checked":true}
  ])",
                    diagnostics));
  auto* group = dynamic_cast<glacier::HeaderedGroupBox*>(form.widget("filter"));
  auto* leaf = dynamic_cast<glacier::HeaderedGroupBox*>(form.widget("leaf"));
  auto* input = form.widget("query");
  require(leaf && leaf->isChecked() && !leaf->layout());
  require(group && group->isCheckable() && !group->isChecked() && group->title() == "Filter");
  require(input && input->parentWidget() == group && !input->isEnabled());
  group->setInlineHeaderWidth(80);
  require(input->geometry().width > 0 && input->geometry().x >= group->geometry().x + 80);
  group->setChecked(true);
  require(input->isEnabled());
  group->setChecked(false);
  require(!input->isEnabled());

  require(form.load(R"({"type":"HeaderedGroupBox","text":"Filter","checked":false,"children":[{"type":"LineEdit","id":"input"}]})", diagnostics));
  require(form.childCount() == 1 && form.childAt(0) == form.widget("input") && !form.childAt(1));
  require(!form.widget("input")->isEnabled());
  for (auto type : {glacier::render::InputEventType::MouseDown, glacier::render::InputEventType::MouseUp}) {
    require(form.handleEvent({.type = type, .x = 18, .y = 10, .button = 1}));
  }

  require(form.widget("input")->isEnabled());
}

void checkPropertyWires() {
  using enum glacier::render::InputEventType;
  glacier::DiagnosticBag diagnostics(glacier::DiagnosticBag::Sink{});
  glacier::JsonLayout form;
  form.setGeometry({0, 0, 500, 550});
  int actions = 0;
  form.action.connect([&](const auto&) {
    ++actions;
  });

  require(form.registerLayout("Caption", R"([{"type":"LineEdit","id":"control"}])", diagnostics));
  require(form.load(R"({
    "children":[
      {"type":"LineEdit","id":"name","text":"Draft"},
      {"type":"Caption","id":"copy"},
      {"type":"CheckBox","id":"option","checked":true,"text":"Original"},
      {"type":"PushButton","id":"pin","checked":false},
      {"type":"GroupBox","id":"panel","children":[{"type":"Label","id":"label"}]},
      {"type":"Spacer","id":"space"}
    ],
    "connections":[
      ["name","textChanged","copy","setText"],
      ["copy","textChanged","name","setText"],
      ["copy","textChanged","option","setText"],
      ["option","textChanged","copy","setText"],
      ["option","toggled","pin","setChecked"],
      ["pin","toggled","option","setChecked"],
      ["option","textChanged","panel","setText"],
      ["panel","textChanged","option","setText"],
      ["panel","textChanged","label","setText"],
      ["label","textChanged","panel","setText"],
      ["name","textChanged","","edited"],
      ["name","textChanged","label","hide"]
    ]
  })",
                    diagnostics));
  auto* option = dynamic_cast<glacier::CheckBox*>(form.widget("option"));
  require(option && option->text() == "Draft" && form.value("pin") == "true");
  require(form.value("label") == "Draft" && actions == 0);
  int changes = 0;
  option->textChanged.connect([&](auto) {
    ++changes;
  });

  for (int i = 0; i < 200; ++i) {
    const auto text = std::to_string(i) + " 日本語";
    require(form.setValue(i % 2 ? "label" : "name", text));
    require(option->text() == text && form.value("copy.control") == text && form.value("name") == text);
    require(form.value("panel") == text && form.value("label") == text && changes == i + 1);
    require(form.setValue("pin", i % 2 ? "true" : "false"));
    require(option->isChecked() == bool(i % 2) && option->text() == text);
  }

  require(!actions && form.widget("label")->isVisible());
  require(form.handleEvent({.type = KeyTab}));
  require(form.handleEvent({.type = TextInput, .text = "!"}));
  require(form.value("label").ends_with("!") && !form.widget("label")->isVisible() && actions == 1);
  const auto center = glacier::util::rectCenter(option->geometry());
  for (auto type : {MouseDown, MouseUp}) {
    require(form.handleEvent({.type = type, .x = center.x, .y = center.y, .button = 1}));
  }

  require(form.value("pin") == "false" && !option->isChecked() && actions == 2);
  require(form.load(R"({"children":[
    {"type":"CheckBox","id":"a","tristate":true,"checkState":"partial"},
    {"type":"CheckBox","id":"b","tristate":true}],
    "connections":[["a","checkStateChanged","b","setCheckState"],["b","checkStateChanged","a","setCheckState"]]})",
                    diagnostics));
  require(form.value("b") == "partial");
  require(form.handleEvent({.type = KeyTab}));
  require(form.handleEvent({.type = KeySpace}) && form.value("b") == "true");
  require(form.setValue("b", "false") && form.value("a") == "false");
  require(form.setValue("b", "partial") && form.value("a") == "partial" && actions == 3);
  for (const auto type : {"Label", "LineEdit", "PushButton", "RadioButton", "CheckBox", "Dial", "SpinBox", "DoubleSpinBox", "ProgressBar", "Slider", "Spring", "Spacer", "Caption", "HBox", "VBox",
                          "Grid", "Canvas", "GroupBox"}) {
    std::string json = R"({"children":[{"type":"TYPE","id":"one","enabled":false},{"type":"Spacer","id":"two","visible":false}],
      "connections":[["one","enabledChanged","two","setEnabled"],["two","enabledChanged","one","setEnabled"],
      ["two","visibilityChanged","one","setVisible"],["one","visibilityChanged","two","setVisible"]]})";
    json.replace(json.find("TYPE"), 4, type);
    require(form.load(json, diagnostics));
    auto* a = form.widget("one");
    auto* b = form.widget("two");
    require(!b->isEnabled() && !a->isVisible());
    int count = 0;
    a->visibilityChanged.connect([&](bool) {
      ++count;
    });

    b->visibilityChanged.connect([&](bool) {
      ++count;
    });

    a->setVisible(true);
    b->setEnabled(true);
    require(b->isVisible() && a->isEnabled() && count == 2);
    b->setVisible(false);
    a->setEnabled(false);
    require(!a->isVisible() && !b->isEnabled() && count == 4);
  }

  require(actions == 3);
}

void checkNumericWires() {
  using enum glacier::render::InputEventType;
  glacier::DiagnosticBag diagnostics(glacier::DiagnosticBag::Sink{});
  glacier::JsonLayout form;
  form.setGeometry({0, 0, 500, 300});
  require(form.load(R"({
 "type":"Canvas","children":[
   {"type":"Dial","id":"pan","min":-100,"max":100,"value":17,"x":20,"y":20,"width":200,"height":200},
   {"type":"SpinBox","id":"amount","min":-100,"max":100,"value":0,"x":280,"y":100,"width":140,"height":34}
 ],"connections":[["pan","valueChanged","amount","setValue"],["amount","valueChanged","pan","setValue"]]
 })",
                    diagnostics));
  auto* dial = dynamic_cast<glacier::Dial*>(form.widget("pan"));
  auto* spin = dynamic_cast<glacier::SpinBox*>(form.widget("amount"));
  require(dial && spin && spin->value() == 17);
  const auto old = dial->geometry();
  require(form.setCanvasPosition(*dial, {30, 25}));
  require(dial->geometry().x == old.x + 10 && dial->geometry().y == old.y + 5);
  glacier::JsonLayout other;
  require(!other.setCanvasPosition(*dial, {1, 2}));
  int emissions = 0;
  int actions = 0;
  form.action.connect([&](const auto&) {
    ++actions;
  });

  dial->valueChanged.connect([&](float) {
    ++emissions;
  });

  spin->valueChanged.connect([&](int) {
    ++emissions;
  });

  for (int i = -400; i <= 400; ++i) {
    const float v = i * .25f;
    const int prior = spin->value();
    const int expected = int(std::round(v));
    const int before = emissions;
    dial->setValue(v);
    require(spin->value() == expected && dial->value() == expected);
    require(emissions == before + (prior != expected ? 2 : 0));
  }

  for (int i = 100; i >= -100; --i) {
    spin->setValue(i);
    require(dial->value() == i);
  }

  require(form.setValue("amount", "-3.5") && dial->value() == -4);
  require(!form.setValue("amount", "2147483648") && !form.setValue("amount", "nan"));
  spin->setValue(3.5f);
  require(dial->value() == 4 && actions == 0);
  auto click = [&](glacier::Vec2 point) {
    const auto before = emissions;
    for (auto type : {MouseDown, MouseUp}) {
      require(form.handleEvent({.type = type, .x = point.x, .y = point.y, .button = 1}));
    }

    require(emissions == before + 2 && spin->value() == dial->value());
  };

  const auto center = glacier::util::rectCenter(dial->geometry());
  click({center.x + 75, center.y});
  require(spin->value() == 67 && actions == 1);
  click(glacier::util::rectCenter(spin->minusButtonRect()));
  require(dial->value() == 66 && actions == 2);
  require(form.handleEvent({.type = KeyUp}) && dial->value() == 67 && actions == 3);
  const auto spinCenter = glacier::util::rectCenter(spin->geometry());
  form.handleEvent({.type = MouseMove, .x = spinCenter.x, .y = spinCenter.y});
  require(form.handleEvent({.type = MouseWheel, .y = 1}) && dial->value() == 68 && actions == 4);
  click({center.x - 75, center.y});
  require(spin->value() == -67 && actions == 5);
  require(form.load(R"({"children":[{"type":"Dial","id":"gain"},{"type":"DoubleSpinBox","id":"precise"},{"type":"SpinBox","id":"whole"}],
 "connections":[["gain","valueChanged","precise","setValue"],["precise","valueChanged","gain","setValue"],["gain","valueChanged","whole","setValue"]]})",
                    diagnostics));
  require(form.setValue("gain", "14.75") && form.value("precise") == "14.75" && form.value("whole") == "15");
  require(form.setValue("precise", "12.25") && form.value("gain") == "12.25" && form.value("whole") == "12");
  require(actions == 5);
}

void checkButtonSizing() {
  struct Sample : glacier::PushButton {
    using glacier::AbstractButton::alignedOrigin;
  };

  Sample button;
  button.setText("Next");
  const auto line = button.sizeHint();
  button.setText("Next\nNext");
  require(button.sizeHint().height > line.height && button.sizeHint().width == line.width);
  const std::array<std::uint8_t, 4> pixel{255, 255, 255, 255};
  button.setIcon(glacier::Image::fromRGBA8(1, 1, pixel));
  button.setIconSize({32, 32});
  button.setTextAlignment(glacier::Alignment::Trailing, glacier::Alignment::Leading);
  require(button.alignedOrigin({20, 10, 100, 64}, {60, 32}, button.horizontalTextAlignment(), button.verticalTextAlignment()) == glacier::Vec2{60, 10});
  button.setFixedSize({90, 60});
  button.setGeometry({1, 2, 400, 400});
  require(button.geometry() == glacier::Rect{1, 2, 90, 60} && button.sizeHint() == glacier::Size{90, 60});
  glacier::RadioButton radio("Message");
  radio.setFixedWidth(40);
  radio.setFixedHeight(38);
  require(radio.sizeHint() == glacier::Size{40, 38});
  glacier::DiagnosticBag diagnostics(glacier::DiagnosticBag::Sink{});
  glacier::JsonLayout form;
  for (auto layout : {"Grid", "HBox", "Canvas"}) {
    auto json = std::string(R"({"type":")") + layout + R"(","padding":0,"spacing":0,"children":[
      {"type":"PushButton","text":"Next\nPage","id":"go","width":96,"height":56,"horizontalTextAlignment":"right","verticalTextAlignment":"bottom"},
      {"type":"LineEdit","id":"next"}]})";
    if (std::string_view(layout) == "Grid") {
      json.insert(1, R"("columns":2,)");
    }

    if (std::string_view(layout) == "Canvas") {
      json = R"({"type":"Canvas","children":[{"type":"PushButton","id":"go","width":96,"height":56,"horizontalTextAlignment":"right","verticalTextAlignment":"bottom"}]})";
    }

    require(form.load(json, diagnostics));
    auto* go = dynamic_cast<glacier::PushButton*>(form.widget("go"));
    require(go && go->horizontalTextAlignment() == glacier::Alignment::Trailing && go->verticalTextAlignment() == glacier::Alignment::Trailing);
    for (float width : {500.f, 115.f}) {
      form.setGeometry({0, 0, width, 30});
      require(go->geometry().size() == glacier::Size{96, 56});
      if (auto* next = form.widget("next")) {
        require(next->geometry().x >= go->geometry().right());
      }
    }
  }

  require(!form.load(R"({"type":"PushButton","horizontalTextAlignment":"top"})", diagnostics));
  require(!form.load(R"({"type":"PushButton","verticalTextAlignment":"left"})", diagnostics));
  require(!form.load(R"({"type":"Label","horizontalTextAlignment":"center"})", diagnostics));
}

void checkTranslatedText() {
  auto& service = glacier::translations();
  const auto subscriptions = service.changed.slotCount();
  glacier::DiagnosticBag diagnostics(glacier::DiagnosticBag::Sink{});
  glacier::JsonLayout form;
  require(form.registerLayout("Choice", R"([{"type":"PushButton","id":"control","text":"Default","translatable":true}])", diagnostics));
  service.setPseudoTranslationEnabled(true);
  require(form.load(R"({
    "type":"GroupBox","text":"Options","translatable":true,"children":[
      {"id":"caption","text":"Title","translatable":true},
      {"type":"Choice","id":"save","text":"Save","translatable":true},
      {"type":"Choice","id":"name","text":"Title"},
      {"type":"LineEdit","id":"field","text":"Title","placeholder":"Enter text","translatable":true}
    ]
  })",
                    diagnostics));
  auto* group = dynamic_cast<glacier::GroupBox*>(form.rootWidget());
  require(group && group->title() == glacier::tr("Options") && form.value("caption") == glacier::tr("Title"));
  require(form.value("save") == glacier::tr("Save") && form.value("name") == "Title" && form.value("field") == glacier::tr("Title"));
  auto* field = dynamic_cast<glacier::LineEdit*>(form.widget("field"));
  require(field && field->placeholderText() == glacier::tr("Enter text"));
  require(!form.load(R"({"text":"Bad","translatable":"true"})", diagnostics));
  require(!form.load(R"([{"text":"Discard","translatable":true},{"type":"Unknown"}])", diagnostics));
  service.setPseudoTranslationEnabled(false);
  require(group->title() == "Options" && form.value("caption") == "Title" && form.value("save") == "Save" && form.value("field") == "Title");
  require(field->placeholderText() == "Enter text");
  require(form.setValue("field", "Edited"));
  service.setPseudoTranslationEnabled(true);
  require(field->placeholderText() == glacier::tr("Enter text"));
  require(form.value("field") == "Edited" && form.value("save") == glacier::tr("Save"));
  require(form.load(R"(["Next"])", diagnostics));
  require(service.changed.slotCount() == subscriptions);

  // A callback registered before the text bindings may reload the form during dispatch.
  auto replace = service.changed.connectScoped([&] {
    require(form.load(R"({"id":"new","text":"New"})", diagnostics));
  });

  require(form.load(R"({"text":"Old","translatable":true})", diagnostics));
  service.setPseudoTranslationEnabled(false);
  require(form.value("new") == "New");
}

void checkTristate() {
  using enum glacier::render::InputEventType;
  glacier::JsonLayout form;
  form.setGeometry({0, 0, 360, 180});
  glacier::DiagnosticBag diagnostics(glacier::DiagnosticBag::Sink{});
  require(form.registerLayout("Choice", R"([{"type":"CheckBox","id":"control","checked":true}])", diagnostics));
  require(form.load(R"({
    "children":[
      {"type":"Choice","id":"all","tristate":true,"checkState":"partial"},
      {"type":"CheckBox","id":"mirror","tristate":true},
      {"type":"CheckBox","id":"binary"}
    ],
    "connections":[
      ["all","checkStateChanged","mirror","setCheckState"],
      ["all","checkStateChanged","binary","setChecked"]
    ]
  })",
                    diagnostics));
  require(form.value("all") == "partial" && form.value("all.control") == "partial");
  require(!form.setValue("binary", "partial"));
  require(!form.setValue("all", "other") && form.value("all") == "partial");
  std::vector<glacier::JsonLayoutEvent> events;
  auto connection = form.action.connectScoped([&](const auto& event) {
    events.push_back(event);
  });

  require(form.handleEvent({.type = KeyTab}));
  for (auto value : {"true", "false", "partial"}) {
    require(form.handleEvent({.type = KeySpace}));
    require(form.value("all") == value && form.value("mirror") == value);
    require(form.value("binary") == (std::string_view(value) == "false" ? "false" : "true"));
    require(!events.empty() && events.back().id == "all" && events.back().action == "checkStateChanged" && events.back().value == value);
  }

  require(form.setValue("all", "false") && form.setValue("all", "partial") && events.size() == 3);
  require(!diagnostics.hasErrors());
  auto* root = form.rootWidget();
  for (auto invalid : {R"({"type":"CheckBox","checkState":"invalid"})", R"({"type":"CheckBox","checked":false,"checkState":"partial"})",
                       R"({"type":"CheckBox","tristate":false,"checkState":"partial"})", R"({"type":"RadioButton","tristate":true})", R"({"type":"CheckBox","tristate":"true"})"}) {
    require(!form.load(invalid, diagnostics) && form.rootWidget() == root);
  }
}

void checkBaseClass() {
  glacier::DiagnosticBag diagnostics(glacier::DiagnosticBag::Sink{});
  glacier::JsonLayout form;
  require(form.load(R"({"type":"Panel","baseClass":"Grid","columns":2,"children":[
    {"type":"Volume","baseClass":"Dial","dialStyle":"volume","value":73,"id":"volume"},
    {"type":"Tool","baseClass":"PushButton","text":"Run","id":"tool","toolTip":"Preview","tabIndex":2,"enabled":false}
  ]})",
                    diagnostics));
  const auto* dial = dynamic_cast<glacier::Dial*>(form.widget("volume"));
  require(dial && dial->dialStyle() == glacier::dialStyleFromName("volume") && dial->value() == 73);
  const auto* button = dynamic_cast<glacier::PushButton*>(form.widget("tool"));
  require(button && button->text() == "Run" && button->toolTip() == "Preview" && button->tabIndex() == 2 && !button->isEnabled());
  require(form.registerLayout("Tool", R"([{"type":"LineEdit","id":"control"}])", diagnostics));
  require(form.load(R"({"type":"Tool","baseClass":"PushButton","id":"tool","text":"Run"})", diagnostics));
  require(dynamic_cast<glacier::LineEdit*>(form.widget("tool.control")) && form.value("tool") == "Run");
  require(!diagnostics.hasErrors());

  require(form.factory().registerType("Broken", [](glacier::Widget&, const glacier::WidgetFactory::Properties&) {
    return glacier::WidgetFactory::Control{};
  }));
  auto* original = form.rootWidget();
  for (const auto* invalid : {R"({"type":"Broken","baseClass":"Label"})", R"({"type":"Unknown","baseClass":"Missing"})", R"({"type":"Unknown","baseClass":false})",
                              R"({"type":"Unknown","baseClass":""})", R"({"baseClass":"Label"})"}) {
    glacier::DiagnosticBag errors(glacier::DiagnosticBag::Sink{});
    require(!form.load(invalid, errors) && errors.hasErrors() && form.rootWidget() == original);
  }
}

void checkGridColumns() {
  glacier::JsonLayout grid;
  grid.setGeometry({20, 40, 340, 160});
  glacier::DiagnosticBag diagnostics(glacier::DiagnosticBag::Sink{});
  require(grid.load(R"({"type":"Grid","columns":3,"padding":8,"spacing":6,"children":["A","A","A","A","A"]})", diagnostics));
  require(grid.childCount() == 5);
  const auto cell = [&](int index) {
    return grid.childAt(index)->geometry();
  };

  require(cell(0).x == 28 && cell(0).y == 48);
  require(cell(0).y == cell(1).y && cell(1).y == cell(2).y);
  require(cell(1).x >= cell(0).right() + 6 && cell(2).x >= cell(1).right() + 6);
  require(cell(3).x == cell(0).x && cell(4).x == cell(1).x);
  require(cell(3).y >= cell(0).bottom() + 6 && cell(4).y == cell(3).y);
  const float rightColumn = cell(2).x;
  grid.setGeometry({20, 40, 640, 160});
  require(cell(2).x > rightColumn && cell(4).x == cell(1).x);

  glacier::DiagnosticBag invalid(glacier::DiagnosticBag::Sink{});
  auto* original = grid.rootWidget();
  for (const auto* source :
       {R"({"type":"Grid","columns":0})", R"({"type":"Grid","columns":-1})", R"({"type":"Grid","columns":2.5})", R"({"type":"Grid","columns":10001})", R"({"type":"VBox","columns":2})"}) {
    require(!grid.load(source, invalid));
    require(grid.rootWidget() == original);
  }

  glacier::LayoutDefinition definition{.root = {.type = "Grid", .columns = 2, .children = {{.text = "A"}, {.text = "B"}, {.text = "C"}}}};
  require(grid.load(definition, diagnostics));
  require(cell(1).x > cell(0).x && cell(1).y == cell(0).y);
  require(cell(2).x == cell(0).x && cell(2).y > cell(0).y);
  definition.root.columns.reset();
  require(grid.load(definition, diagnostics));
  require(cell(0).x == cell(1).x && cell(1).x == cell(2).x);
  require(cell(0).y < cell(1).y && cell(1).y < cell(2).y);
  require(!diagnostics.hasErrors());
}
} // namespace

int main() {
  checkNumericWires();
  checkHeaderedGroup();
  checkDeviceLayouts();
  checkNestedDeviceLayouts();
  checkFileOrientation();
  checkTabPages();
  checkMovingPages();
  checkSharedTabs();
  checkTreePointer();
  checkListWidget();
  checkPropertyWires();
  checkBaseClass();
  checkGridColumns();
  checkButtonSizing();
  checkTranslatedText();
  checkTristate();
  using enum glacier::render::InputEventType;

  struct PluginButton final : glacier::PushButton {};

  glacier::JsonLayout flow;
  flow.setGeometry({0, 0, 800, 100});
  glacier::DiagnosticBag diagnostics(glacier::DiagnosticBag::Sink{});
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
  glacier::DiagnosticBag invalidBuddy(glacier::DiagnosticBag::Sink{});
  require(!flow.load(R"([{"text":"Broken","buddy":"missing"}])", invalidBuddy));
  require(flow.widget("name")->isFocused());
  glacier::JsonLayout plugin;
  plugin.setGeometry({0, 0, 260, 100});
  require(plugin.factory().registerType<PluginButton>("RunTool"));
  require(!plugin.factory().registerType<PluginButton>("RunTool"));
  require(plugin.load(R"({"children":[{"type":"RunTool","id":"run","text":"Go"},{"id":"message","text":"Ready"}],"connections":[["run","clicked","message","setText"]]})", diagnostics));
  require(dynamic_cast<PluginButton*>(plugin.widget("run")) != nullptr);
  require(plugin.handleEvent({.type = KeyTab}));
  require(plugin.handleEvent({.type = KeySpace}));
  require(plugin.value("message") == "Go");
  glacier::JsonLayout form;
  form.setGeometry({20, 40, 440, 260});
  std::vector<glacier::JsonLayoutEvent> actions;
  form.action.connect([&](const auto& event) {
    actions.push_back(event);
  });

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
  auto* name = dynamic_cast<glacier::LineEdit*>(form.widget("name"));
  auto* save = dynamic_cast<glacier::PushButton*>(form.widget("save"));
  require(name && save && name->placeholderText() == "Your name");
  require(save->geometry().x > form.widget("enabled")->geometry().x);
  require(form.value("enabled") == "true" && form.value("volume") == "42");
  require(form.setValue("name", "Ana") && name->text() == "Ana");
  require(!form.setValue("volume", "nan") && !form.setValue("volume", "5px"));
  require(!form.setValue("enabled", "maybe") && !form.setValue("missing", "1"));
  require(actions.empty());

  auto send = [&](glacier::render::InputEventType type, glacier::Vec2 point = {}) {
    return form.handleEvent({.type = type, .x = point.x, .y = point.y, .button = 1});
  };

  require(send(KeyTab) && glacier::FocusChain(form).current() == name);
  require(form.handleEvent({.type = TextInput, .text = "é"}));
  require(actions.back().id == "name" && actions.back().action == "textChanged" && actions.back().value == "Anaé");
  require(send(KeyBackspace) && form.value("name") == "Ana");
  const auto edits = actions.size();
  require(send(KeySelectAll) && name->selectedText() == "Ana" && actions.size() == edits);
  require(form.handleEvent({.type = TextInput, .text = "Ana"}) && !name->hasSelectedText() && actions.size() == edits);
  require(send(KeySelectAll) && send(KeyDelete) && form.value("name").empty() && actions.size() == edits + 1);
  require(form.handleEvent({.type = TextInput, .text = "Ana"}) && actions.back().value == "Ana" && actions.size() == edits + 2);
  require(send(KeyTab) && send(KeySpace));
  require(actions.back().id == "enabled" && actions.back().action == "toggled" && actions.back().value == "false");
  require(send(KeyTab) && send(KeyEnter));
  require(actions.back().id == "save" && actions.back().action == "apply");
  require(send(KeyTab) && send(KeyRight));
  require(actions.back().value == "43" && actions.back().action == "valueChanged");
  require(send(KeyTab) && name->isFocused());

  const auto count = actions.size();
  const auto rect = save->geometry();
  const glacier::Vec2 point{rect.x + 2, rect.y + 2};
  require(!form.isCanvas() && form.childCount() == 5);
  require(form.indexAt(point) == 2 && form.widgetAt(point) == save);
  require(send(MouseDown, point) && save->isPressed());
  require(send(MouseUp) && !save->isPressed() && actions.size() == count);
  for (const auto interruption : {MouseMove, MouseLeave}) {
    require(send(MouseDown, point) && save->isPressed());
    require(form.handleEvent({.type = interruption, .leftButtonHeld = false}));
    require(!save->isPressed());
    send(MouseUp, point);
    require(actions.size() == count);
  }

  // Leaving while still held preserves capture for release back inside.
  require(send(MouseDown, point));
  form.handleEvent({.type = MouseLeave, .leftButtonHeld = true});
  require(save->isPressed() && send(MouseUp, point));
  require(actions.size() == count + 1 && actions.back().action == "apply");

  glacier::render::RendererConfig config;
  config.backend = glacier::render::BackendType::Null;
  glacier::render::Renderer renderer(config);
  const auto theme = glacier::Theme::glacier();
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
  require(form.childAt(0)->geometry() == glacier::Rect{30, 60, 140, 40});
  require(form.childAt(1)->geometry().width == form.childAt(1)->sizeHint().width);
  require(form.indexAt({0, 0}) == -1 && form.indexAt({31, 61}) == 0);
  const glacier::Vec2 overlap{75, 70};
  require(form.indexAt(overlap) == 1 && form.widgetAt(overlap) == form.widget("front"));
  send(MouseMove, overlap);
  require(!form.childAt(0)->isHovered() && form.childAt(1)->isHovered());
  require(send(MouseDown, overlap) && send(MouseUp, overlap));
  require(actions.back().id == "front");
  form.setGeometry({50, 60, 380, 200});
  require(form.childAt(0)->geometry() == glacier::Rect{60, 80, 140, 40});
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
