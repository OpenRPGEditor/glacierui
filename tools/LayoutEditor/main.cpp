#include "glacier/core/Application.hpp"
#include "glacier/core/CommandLineParser.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/dock/DockManager.hpp"
#include "glacier/widgets/bars/ToolBar.hpp"
#include "glacier/widgets/containers/LayoutEditor.hpp"
#include "glacier/widgets/containers/LayoutProperties.hpp"
#include "glacier/widgets/dialogs/FileDialog.hpp"
#include "glacier/widgets/display/ToolTip.hpp"
#include "LayoutCompiler.hpp"
#include "ResourceEditor.hpp"
#include "SourcePair.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <fstream>
#include <iostream>
#include <print>

namespace {
using namespace glacier;

constexpr auto Example = R"([
  {"text":"Workspace","translatable":true},
  {"type":"LineEdit","id":"name","placeholder":"Project name","translatable":true},
  {"type":"CheckBox","id":"autosave","text":"Save automatically","translatable":true},
  {"type":"PushButton","text":"Create workspace","translatable":true,"action":"create"}
])";

bool snapshot(render::RenderWindow& window, const std::filesystem::path& file) {
  std::vector<uint8_t> pixels;
  uint32_t width{};
  uint32_t height{};
  if (!window.readPixelsRGBA8(pixels, width, height))
    return false;
  std::ofstream output(file, std::ios::binary);
  output << "P6\n" << width << ' ' << height << "\n255\n";
  for (size_t i = 0; i + 3 < pixels.size(); i += 4)
    output.write(reinterpret_cast<const char*>(pixels.data() + i), 3);
  output.close();
  return output.good();
}

} // namespace

int main(int argc, char** argv) {
  using namespace glacier;
  CommandLineParser cli("glacier_editor [options] [layout.json | resources.grc]");
  cli.add({"--widget", "Register a custom widget descriptor (repeatable)", "FILE", true});
  cli.add({"--preview", "Start in preview mode", "", false, "mode"});
  cli.add({"--connections", "Edit signal connections", "", false, "mode"});
  cli.add({"--snapshot", "Write a PPM image and exit", "FILE"});
  cli.add({"--smoke", "Run a short headless check"});
  cli.add({"--profile", "Measure rendering performance"});
  if (!cli.parse(argc, argv)) {
    std::cerr << cli.error() << "\nTry --help for usage.\n";
    return 2;
  }
  if (cli.has("--help")) {
    std::cout << cli.help();
    return 0;
  }
  std::filesystem::path file = cli.positional();
  std::filesystem::path capture = cli.value("--snapshot");
  std::vector<std::filesystem::path> widgetFiles;
  for (const auto& path : cli.values("--widget"))
    widgetFiles.emplace_back(path);
  const bool profile = cli.has("--profile");
  const bool smoke = cli.has("--smoke");
  bool design = !cli.has("--preview");
  bool connect = cli.has("--connections");
  if (profile && (smoke || !capture.empty())) {
    std::cerr << "--profile cannot be combined with --smoke or --snapshot\n";
    return 2;
  }
  const bool example = file.empty() && smoke;
  if (file.empty())
    file = "layout.json";

  Application app("GlacierUI Layout Editor");
  render::Renderer renderer({.vsync = false, .initialWidth = 1320, .initialHeight = 800, .windowTitle = tr("GlacierUI Layout Editor")});
  auto& window = renderer.window();
  ResourceEditor resources(window);
  bool resourceMode = file.extension() == ".grc";
  bool confirmClose = false;
  if (resourceMode) {
    if (!resources.open(file)) {
      std::cerr << resources.message() << '\n';
      return 1;
    }
    file = file.parent_path() / "layout.json";
    std::error_code ec;
    for (unsigned n = 1; std::filesystem::exists(file, ec); ++n)
      file = file.parent_path() / ("layout" + std::to_string(n) + ".json");
    if (ec) {
      std::cerr << ec.message() << '\n';
      return 1;
    }
  }
  LayoutEditor editor;
  using namespace glacier::dock;
  LayoutProperties inspector(editor);
  LayoutPalette palette(editor);
  DockWidget propertyDock(tr("Properties"));
  DockWidget widgetDock(tr("Widgets"));
  propertyDock.setContentWidget(&inspector);
  widgetDock.setContentWidget(&palette);
  WindowManager windows(renderer.device());
  DockManager docks(&windows);
  docks.setCentralWidget(&editor);
  docks.addDockWidget(&propertyDock, DockArea::Right);
  docks.splitDockWidget(&propertyDock, &widgetDock, DockArea::Bottom, .53f);
  docks.setRightRatio(.28f);
  DiagnosticBag diagnostics;
  for (const auto& path : widgetFiles) {
    auto name = path.stem();
    if (name.extension() == ".widget")
      name = name.stem();
    std::ifstream input(path, std::ios::binary);
    std::string json(std::istreambuf_iterator<char>{input}, {});
    if (!input || !editor.preview().registerLayout(name.string(), json, diagnostics)) {
      std::cerr << "Cannot register " << path << " " << diagnostics.lastError() << '\n';
      return 1;
    }
  }
  editor.setDesignMode(design);
  editor.setConnectionMode(connect);
  editor.setToolBarVisible(false);
  ToolBar modes;
  Action designMode(trKey("Design"));
  Action connections(trKey("Connections"));
  Action preview(trKey("Preview"));
  Action resourceModeAction(trKey("Resources"));
  ActionGroup exclusive;
  for (auto* mode : {&designMode, &connections, &preview, &resourceModeAction}) {
    exclusive.addAction(mode);
    modes.addAction(mode);
  }
  Action json(trKey("JSON"));
  Action snap(trKey("Snap"));
  Action widgets(trKey("Widgets"));
  Action vsync(trKey("VSync"));
  for (auto* action : {&json, &snap, &widgets, &vsync})
    action->setCheckable(true);
  ToolBar tools;
  Action undo(trKey("Undo"));
  Action redo(trKey("Redo"));
  Action spring(trKey("Spring"));
  Action remove(trKey("Remove"));
  for (auto* action : {&undo, &redo, &snap, &spring, &remove, &widgets, &json})
    tools.addAction(action);
  ToolBar files;
  Action exportC(trKey("Export C"));
  Action exportCpp(trKey("Export C++"));
  Action updateSources(trKey("Update sources"));
  Action save(trKey("Save"));
  Action reload(trKey("Reload"));
  for (auto* action : {&exportC, &exportCpp, &vsync, &reload, &save})
    files.addAction(action);
  const std::array bars{&modes, &tools, &files};
  for (auto* bar : bars) {
    bar->setMovable(false);
    bar->setButtonSize(28);
  }
  resourceModeAction.triggered.connect([&](bool) { resourceMode = true; });
  for (auto* mode : {&designMode, &connections, &preview})
    mode->triggered.connect([&](bool) { resourceMode = false; });
  designMode.triggered.connect([&](bool) { editor.setDesignMode(true); });
  connections.triggered.connect([&](bool) { editor.setConnectionMode(true); });
  preview.triggered.connect([&](bool) { editor.setDesignMode(false); });
  undo.triggered.connect([&](bool) { editor.undo(); });
  redo.triggered.connect([&](bool) { editor.redo(); });
  snap.triggered.connect([&](bool active) { editor.setSnapToGrid(active); });
  spring.triggered.connect([&](bool) { editor.addSpring(); });
  remove.triggered.connect([&](bool) { editor.removeSelection(); });
  widgets.triggered.connect([&](bool active) { editor.setPaletteVisible(active); });
  json.triggered.connect([&](bool active) {
    editor.setJsonVisible(active);
    editor.setGeometry(editor.geometry());
  });
  std::string title;

  ToolTip tips;
  const auto retranslate = [&] {
    designMode.setToolTip(tr("Place, move and resize widgets"));
    connections.setToolTip(tr("Drag from a widget to its target to connect them.\nRepeat a connection to remove it."));
    preview.setToolTip(tr("Try the form with live controls.\nThe event log shows which signals fire."));
    resourceModeAction.setToolTip(tr("Manage files and groups in a resource manifest"));
    undo.setToolTip(tr("Undo the last layout change"));
    redo.setToolTip(tr("Restore the last undone change"));
    snap.setToolTip(tr("Align widgets to the grid while moving or resizing"));
    spring.setToolTip(tr("Insert flexible space between widgets"));
    remove.setToolTip(tr("Remove the selected widget"));
    widgets.setToolTip(tr("Show or hide the widget palette"));
    json.setToolTip(tr("Show or hide the layout source"));
    exportC.setToolTip(tr("Generate a C header and source file"));
    exportCpp.setToolTip(tr("Generate a C++ header and source file"));
    updateSources.setText(tr(updateSources.objectName()));
    vsync.setToolTip(tr("Synchronize drawing with the display refresh rate"));
    reload.setToolTip(tr("Reload the layout from disk"));
    save.setToolTip(tr("Save the layout to disk"));
    resources.translateToolTips();
    title.clear();
    for (auto* bar : bars)
      for (auto* action : bar->items())
        action->setText(tr(action->objectName()));
    propertyDock.setTitle(tr("Properties"));
    widgetDock.setTitle(tr("Widgets"));
  };
  retranslate();
  auto translationChange = translations().changed.connectScoped(retranslate);
  vsync.setCheckable(true);
  std::error_code ec;
  bool exists = !resourceMode && !example && std::filesystem::exists(file, ec);
  if (ec) {
    std::cerr << ec.message() << '\n';
    return 1;
  }
  if (exists) {
    if (!editor.load(file) && editor.isValid()) {
      std::cerr << editor.error() << '\n';
      return 1;
    }
  } else {
    editor.setSource(Example);
  }

  std::string saved(editor.source());
  bool confirmReload = false;
  std::string message = exists ? "" : tr("New layout");
  editor.sourceChanged.connect([&](std::string_view text) {
    message = text == saved ? "" : tr("Unsaved changes");
    confirmReload = false;
  });
  vsync.triggered.connect([&](bool) {
    if (!window.setVSync(vsync.isChecked())) {
      vsync.setChecked(!vsync.isChecked());
      message = tr("VSync setting unavailable");
    }
  });

  FileDialog exportDialog;
  auto exportLayout = [&](bool cpp) {
    FileDialog::Options options;
    options.mode = FileDialog::Mode::SaveFile;
    options.directory = file.parent_path();
    options.title = tr("Export layout source pair");
    auto name = file.stem();
    if (name.extension() == ".ui" || name.extension() == ".widget")
      name = name.stem();
    options.fileName = name;
    options.fileName += cpp ? ".hpp" : ".h";
    options.filters = {{tr("C++ source pair"), "*.hpp *.cpp"}, {tr("C source pair"), "*.h *.c"}};
    if (!cpp)
      std::swap(options.filters[0], options.filters[1]);
    exportDialog.open(std::move(options), &window);
  };
  exportC.triggered.connect([&](bool) { exportLayout(false); });
  exportCpp.triggered.connect([&](bool) { exportLayout(true); });
  const SourcePair pair(file);
  const auto sourcePath = SourcePair::sourcePath;
  std::filesystem::path currentHeader;
  const auto refreshPair = [&] {
    const auto header = editor.isValid() ? pair.find(editor.sourceHeader()) : std::filesystem::path{};
    if (currentHeader == header)
      return;
    if (!currentHeader.empty())
      files.removeAction(&updateSources);
    currentHeader = header;
    if (!currentHeader.empty()) {
      updateSources.setToolTip(trFormat("Regenerate {} and {}", pair.relativeHeader(header), sourcePath(header).filename().string()));
      files.addAction(&updateSources);
    }
  };
  refreshPair();
  auto writePair = [&](const std::filesystem::path& output, std::string symbol = {}) {
    if (symbol.empty())
      symbol = output.stem().string();
    for (auto& c : symbol)
      if (!std::isalnum(static_cast<unsigned char>(c)))
        c = '_';
    if (!guic::validSymbol(symbol))
      symbol = "ExportedLayout";
    if (!compileLayoutPair(editor.source(), output, symbol, message))
      return;
    const auto destination = pair.relativeHeader(output);
    if (destination.empty()) {
      message = tr("Exported outside the project. The layout link was left unchanged.");
      return;
    }
    const bool clean = exists && editor.source() == saved;
    if (!editor.setSourceHeader(destination)) {
      message = tr("Exported files, but could not link the layout");
      return;
    }
    if (clean && saved != editor.source()) {
      if (!editor.save(file)) {
        message = std::string(editor.error());
        return;
      }
      saved = editor.source();
    }
    refreshPair();
    message =
        editor.source() != saved ? tr("Exported sources. Save the layout to keep your changes.") : trFormat("Updated {} and {}", output.filename().string(), sourcePath(output).filename().string());
  };
  updateSources.triggered.connect([&](bool) {
    const auto output = pair.find(editor.sourceHeader());
    if (!editor.isValid() || output.empty() || output != currentHeader) {
      message = tr("Source pair changed. Check the export destination.");
      return;
    }
    const auto symbol = SourcePair::symbol(output);
    if (symbol.empty()) {
      message = tr("Could not identify the generated layout declaration");
      return;
    }
    writePair(output, symbol);
  });
  std::filesystem::path pendingHeader;
  FileDialog replaceSource;
  exportDialog.accepted.connect([&] {
    const auto& header = exportDialog.selectedPath();
    if (header.extension() != ".hpp" && header.extension() != ".h") {
      message = tr("Choose a .hpp or .h header for the source pair");
      return;
    }
    const auto source = sourcePath(header);
    std::error_code ec;
    if (std::filesystem::equivalent(file, header, ec) || std::filesystem::equivalent(file, source, ec)) {
      message = tr("Choose a different file from the source layout");
      return;
    }
    if (std::filesystem::exists(source, ec)) {
      pendingHeader = header;
      FileDialog::Options options;
      options.mode = FileDialog::Mode::SaveFile;
      options.directory = source.parent_path();
      options.fileName = source.filename();
      options.title = trFormat("Confirm replacement of {}", source.filename().string());
      replaceSource.open(std::move(options), &window);
    } else if (!ec)
      writePair(header);
    else
      message = ec.message();
  });
  replaceSource.accepted.connect([&] {
    if (replaceSource.selectedPath().lexically_normal() == sourcePath(pendingHeader).lexically_normal())
      writePair(pendingHeader);
    else
      message = tr("Export cancelled. Both files must share a name.");
  });
  save.triggered.connect([&](bool) {
    if (editor.save(file)) {
      exists = true;
      saved = editor.source();
      message = tr("Saved");
      confirmReload = false;
    }
  });
  reload.triggered.connect([&](bool) {
    if (editor.source() != saved && !confirmReload) {
      confirmReload = true;
      message = tr("Reload again to discard changes");
      return;
    }
    if (editor.load(file) || !editor.isValid()) {
      saved = editor.source();
      message = tr("Reloaded");
    }
    confirmReload = false;
  });
  using Clock = std::chrono::steady_clock;
  constexpr int Samples = 1000;
  std::array<std::vector<double>, 3> times;
  for (auto& series : times)
    series.reserve(Samples);
  constexpr auto translationInterval = std::chrono::milliseconds(500);
  auto nextTranslationCheck = Clock::now() + translationInterval;
  int frame = 0;
  const auto theme = Theme::glacier();
  const auto route = [&](DockWidget* source, const render::InputEvent& event) {
    const auto active = [&](DockWidget& dock) { return source ? source == &dock : !dock.isFloating() && docks.isDockActive(&dock); };
    if (active(propertyDock) && inspector.handleEvent(event))
      return;
    if (active(widgetDock) && palette.handleEvent(event))
      return;
    if (!source || source == &widgetDock)
      editor.handleEvent(event);
  };
  constexpr int Warmup = 60;
  do {
    const auto start = Clock::now();
    if (start >= nextTranslationCheck) {
      (void)translations().poll();
      refreshPair();
      nextTranslationCheck = start + translationInterval;
    }
    const auto metrics = window.displayMetrics();
    propertyDock.setVisible(!resourceMode && editor.designMode());
    widgetDock.setVisible(!resourceMode && editor.paletteRequested());
    const auto caption = (resourceMode ? resources.file() : file).filename().string() + (resources.dirty() ? " *" : "") + " — " + tr("GlacierUI Layout Editor") +
                         (confirmClose                      ? " — " + tr("Close again to discard resource edits")
                          : resourceMode || message.empty() ? ""
                                                            : " — " + message);
    if (title != caption) {
      title = caption;
      window.setTitle(title);
    }
    (resourceMode ? resourceModeAction : editor.connectionMode() ? connections : editor.designMode() ? designMode : preview).setChecked(true);
    undo.setEnabled(editor.canUndo());
    redo.setEnabled(editor.canRedo());
    snap.setChecked(editor.snapToGrid());
    widgets.setChecked(editor.paletteRequested());
    json.setChecked(editor.isJsonVisible());
    for (auto* action : {&snap, &widgets, &spring})
      action->setEnabled(editor.designMode() && editor.isValid());
    remove.setEnabled(editor.designMode() && editor.selectedIndex() >= 0);
    float x = 0;
    float y = 0;
    const auto width = metrics.logicalViewportWidth();
    const auto height = metrics.logicalViewportHeight();
    for (auto* bar : bars) {
      const auto size = bar->sizeHint();
      if (x > 0 && x + size.width > width) {
        x = 0;
        y += size.height;
      }
      bar->setGeometry({x, y, bar == &files ? width - x : size.width, size.height});
      x += size.width;
    }
    const float top = resourceMode ? modes.geometry().bottom() : files.geometry().bottom();
    if (resourceMode)
      resources.layout({0, top, width, util::max(0.f, height - top)});
    else
      docks.layout({0, top, width, util::max(0.f, height - top)});
    exportC.setEnabled(editor.isValid());
    exportCpp.setEnabled(editor.isValid());
    reload.setEnabled(exists);
    save.setEnabled(editor.isValid());

    inspector.pollPopupEvents();
    exportDialog.poll();
    replaceSource.poll();
    render::InputEvent event{};
    while (window.pollEvent(event)) {
      tips.handleEvent(event);
      if (event.type == render::InputEventType::Quit) {
        if (!resources.dirty() || confirmClose)
          return 0;
        confirmClose = true;
        continue;
      }
      if (!propertyDock.isFloating() && inspector.isPopupVisible() && inspector.handleEvent(event))
        continue;
      if (event.type == render::InputEventType::MouseDown || event.type == render::InputEventType::TextInput)
        confirmClose = false;
      if (resourceMode && (resources.modal() || event.type != render::InputEventType::MouseDown || event.y >= modes.geometry().bottom())) {
        if (event.type == render::InputEventType::MouseMove)
          modes.handleMouseMove({event.x, event.y});
        resources.handle(event);
        continue;
      }
      if (replaceSource.isOpen()) {
        replaceSource.handle(event, {0, 0, width, height});
        continue;
      }
      if (exportDialog.isOpen()) {
        exportDialog.handle(event, {0, 0, width, height});
        continue;
      }
      const Vec2 point{event.x, event.y};
      if (event.type == render::InputEventType::MouseMove)
        for (auto* bar : bars)
          bar->handleMouseMove(point);
      if (event.type == render::InputEventType::MouseDown && event.button == 1 && point.y < top) {
        for (auto* bar : bars)
          if ((!resourceMode || bar == &modes) && bar->geometry().contains(point))
            bar->handleClick(point);
        continue;
      }
      if (!docks.handleEvent(event))
        route(nullptr, event);
    }
    if (!resourceMode && !exportDialog.isOpen() && !replaceSource.isOpen())
      docks.pollFloatingWindowEvents(route);
    const auto ready = Clock::now();
    renderer.beginFrame(theme);
    if (resourceMode) {
      modes.render(renderer, theme);
      resources.render(renderer, theme);
    } else {
      for (auto* bar : bars)
        bar->render(renderer, theme);
      docks.render(renderer, theme);
      exportDialog.render(renderer, theme);
      replaceSource.render(renderer, theme);
    }
    if (resourceMode && !resources.modal()) {
      tips.track(modes);
      resources.trackToolTips(tips);
    } else if (!resourceMode && !exportDialog.isOpen() && !replaceSource.isOpen()) {
      tips.track(editor);
      for (auto* bar : bars)
        tips.track(*bar);
    }
    tips.render(renderer, theme, {0, 0, width, height});
    const auto drawn = Clock::now();
    renderer.endFrame(capture.empty());
    if (!resourceMode)
      docks.renderFloatingWindows(renderer, theme);
    if (profile && ++frame > Warmup) {
      const auto end = Clock::now();
      using Microseconds = std::chrono::duration<double, std::micro>;
      times[0].push_back(Microseconds(ready - start).count());
      times[1].push_back(Microseconds(drawn - ready).count());
      times[2].push_back(Microseconds(end - start).count());
      if (frame == Warmup + Samples) {
        constexpr std::array names{"layout and input", "begin and draw", "whole frame including presentation"};
        for (size_t i = 0; i < times.size(); ++i) {
          auto& values = times[i];
          std::ranges::sort(values);
          std::println("{} in us  median {:.1f}  p95 {:.1f}  p99 {:.1f}  worst {:.1f}", names[i], values[500], values[949], values[989], values.back());
        }
        std::println("Frames over 100 us  {} / {}", std::ranges::count_if(times.back(), [](double time) { return time > 100; }), Samples);
        break;
      }
    }
    if (!capture.empty())
      return snapshot(window, capture) ? 0 : 1;
  } while (!smoke && window.isNativeWindow() && window.isOpen());
  return editor.isValid() ? 0 : 1;
}
