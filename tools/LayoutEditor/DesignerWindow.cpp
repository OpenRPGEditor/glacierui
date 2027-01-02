#include "glacier/widgets/windows/DesignerWindow.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/dock/DockManager.hpp"
#include "glacier/widgets/bars/ToolBar.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/LayoutEditor.hpp"
#include "glacier/widgets/containers/LayoutProperties.hpp"
#include "glacier/widgets/dialogs/FileDialog.hpp"
#include "glacier/widgets/display/ToolTip.hpp"
#include "LayoutCompiler.hpp"
#include "PlacementDocumentPriv.hpp"
#include "ResourceEditor.hpp"
#include "SourcePair.hpp"
#include "TextFileDialogPriv.hpp"
#include <utility>

#include "EditorPrompt.hpp"
#include "glacier/widgets/bars/MenuBar.hpp"
#include "HelpBrowser.hpp"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <optional>

namespace glacier {
namespace fs = std::filesystem;

struct DesignerWindow::Impl {
  DesignerWindow& owner;
  render::RenderWindow& window;
  ResourceEditor resources;
  LayoutEditor editor;
  LayoutProperties inspector{editor};
  LayoutPalette palette{editor};
  dock::DockWidget propertyDock{tr("Properties")};
  dock::DockWidget widgetDock{tr("Widgets")};
  std::unique_ptr<dock::WindowManager> windows;
#if GLACIER_DEV_LAYOUTS
  Action editModes{trKey("Edit mode toolbar")}, editTools{trKey("Edit tools toolbar")}, editFiles{trKey("Edit file toolbar")};
  std::unique_ptr<DesignerWindow> live;
  render::RenderWindow* child = nullptr;
  bool closeAfterChild = false;
  bool attached = false;
  bool liveSnapshot = false;

  void editToolbar(ToolBar& bar) {
    if (live || !windows) {
      return;
    }

    LayoutDefinition snapshot{.root = {.type = "Canvas", .id = "toolbar"}};
    for (auto* action : bar.items()) {
      const auto rect = bar.localBounds(*action);
      snapshot.root.children.push_back({.type = "PushButton",
                                        .id = "action" + std::to_string(snapshot.root.children.size()),
                                        .text = std::string(action->text()),
                                        .toolTip = std::string(action->toolTip()),
                                        .x = rect.x,
                                        .y = rect.y,
                                        .width = rect.width,
                                        .height = rect.height});
    }

    child = windows->createWindow({.title = tr("Live designer"), .width = 1120, .height = 640});
    if (!child) {
      message = tr("Could not open the live designer");
      return;
    }

    live = std::make_unique<DesignerWindow>(*child);
    live->setDocument(snapshot.toJson());
    live->m_impl->message = tr("Live toolbar — edit positions, sizes, labels and tooltips");
    attached = true;
    live->m_impl->liveSnapshot = true;
    live->documentChanging.connect([this] {
      attached = false;
      live->m_impl->liveSnapshot = false;
    });

    live->editor().sourceChanged.connect([this, &bar](std::string_view) {
      if (!attached || !live->editor().isValid()) {
        return;
      }

      auto& preview = live->editor().preview();
      auto* root = preview.rootWidget();
      if (!root || root->children().size() != bar.items().size()) {
        live->m_impl->message = tr("Keep all original toolbar buttons and IDs");
        return;
      }

      const auto origin = root->contentsRect();
      std::vector<Rect> bounds;
      std::vector<PushButton*> buttons;
      for (size_t i = 0; i < bar.items().size(); ++i) {
        auto* button = dynamic_cast<PushButton*>(preview.widget("action" + std::to_string(i)));
        if (!button || button->parent() != root) {
          live->m_impl->message = tr("Keep all original toolbar buttons and IDs");
          return;
        }

        const auto rect = button->geometry();
        bounds.push_back({rect.x - origin.x, rect.y - origin.y, rect.width, rect.height});
        buttons.push_back(button);
      }

      for (size_t i = 0; i < buttons.size(); ++i) {
        bar.items()[i]->setText(std::string(buttons[i]->text()));
        bar.items()[i]->setToolTip(std::string(buttons[i]->toolTip()));
      }

      bar.setLocalBounds(std::move(bounds));
      live->m_impl->message = tr("Live toolbar");
    });
  }
#endif
  dock::DockManager docks;
  ToolTip tips;
  MenuBar menu;
  EditorPrompt prompt;
  TextFileDialog textFile{editor, &window};
  int editMenuIndex{};
  HelpBrowser browser;
  FileDialog documentDialog, exportDialog, replaceSource;
  fs::path file, currentHeader, pendingHeader;
  SourcePair pair{fs::path{}};
  std::optional<PlacementDocument> placement;
  std::string saved, title, message;
  bool exists{}, resourceMode{}, closing{}, finished{}, savingAs{};
  std::function<void()> continuation;
  using Clock = std::chrono::steady_clock;
  Clock::time_point nextTranslationCheck{};
  Timing timing;
  ToolBar modes, tools, files;
  Action designMode{trKey("Design")};
  Action connections{trKey("Connections")};
  Action buddies{trKey("Buddies")};
  Action tabOrder{trKey("Tab order")};
  Action preview{trKey("Preview")};
  Action resourceModeAction{trKey("Resources")};
  Action json{trKey("JSON")};
  Action snap{trKey("Snap")};
  Action widgets{trKey("Widgets")};
  Action vsync{trKey("VSync")};
  Action undo{trKey("Undo")};
  Action redo{trKey("Redo")};
  Action spring{trKey("Spring")};
  Action remove{trKey("Remove")};
  Action exportC{trKey("Export C")};
  Action exportCpp{trKey("Export C++")};
  Action updateSources{trKey("Update sources")};
  Action save{trKey("Save")};
  Action reload{trKey("Reload")};

  Action newLayout{trKey("New layout")}, openLayout{trKey("Open layout...")}, saveAs{trKey("Save as...")}, quit{trKey("Close designer")};
  Action help{trKey("Search help...")}, about{trKey("About GlacierUI Designer")};
  ActionGroup exclusive;
  std::array<ToolBar*, 3> bars{&modes, &tools, &files};
  ScopedConnection translationChange;

  Impl(DesignerWindow& host, render::RenderWindow& target)
  : owner(host)
  , window(target)
  , resources(target) {
    window.deferCloseRequests(true);
    saved = editor.source();
    editor.setDesignMode(true);
    editor.setToolBarVisible(false);
    propertyDock.setContentWidget(&inspector);
    widgetDock.setContentWidget(&palette);

    docks.setCentralWidget(&editor);
    docks.addDockWidget(&propertyDock, dock::DockArea::Right);
    docks.splitDockWidget(&propertyDock, &widgetDock, dock::DockArea::Bottom, .53f);
    docks.setRightRatio(.28f);
    for (auto* mode : {&designMode, &connections, &buddies, &tabOrder, &preview, &resourceModeAction}) {
      exclusive.addAction(mode);
      modes.addAction(mode);
    }

    for (auto* action : {&json, &snap, &widgets, &vsync}) {
      action->setCheckable(true);
    }

    for (auto* action : {&undo, &redo, &snap, &spring, &remove, &widgets, &json}) {
      tools.addAction(action);
    }

    for (auto* action : {&exportC, &exportCpp, &vsync, &reload, &save}) {
      files.addAction(action);
    }

    for (auto* bar : bars) {
      bar->setMovable(false);
      bar->setButtonSize(28);
    }

    resourceModeAction.triggered.connect([&](bool) {
      resourceMode = true;
    });

    for (auto* mode : {&designMode, &connections, &buddies, &tabOrder, &preview}) {
      mode->triggered.connect([&](bool) {
        resourceMode = false;
      });
    }

    designMode.triggered.connect([&](bool) {
      editor.setDesignMode(true);
    });

    connections.triggered.connect([&](bool) {
      editor.setConnectionMode(true);
    });

    buddies.triggered.connect([&](bool) {
      editor.setMode(LayoutEditor::Mode::Buddies);
    });

    tabOrder.triggered.connect([&](bool) {
      editor.setMode(LayoutEditor::Mode::TabOrder);
    });

    preview.triggered.connect([&](bool) {
      editor.setDesignMode(false);
    });

    undo.triggered.connect([&](bool) {
      editor.undo();
    });

    redo.triggered.connect([&](bool) {
      editor.redo();
    });

    snap.triggered.connect([&](bool active) {
      editor.setSnapToGrid(active);
    });

    spring.triggered.connect([&](bool) {
      editor.addSpring();
    });

    remove.triggered.connect([&](bool) {
      editor.removeSelection();
    });

    widgets.triggered.connect([&](bool active) {
      editor.setPaletteVisible(active);
    });

    json.triggered.connect([&](bool active) {
      editor.setJsonVisible(active);
      editor.setGeometry(editor.geometry());
    });

    auto addMenu = [this](const char* key, std::initializer_list<Action*> entries) {
      auto* group = menu.addMenu(key);
      for (auto* action : entries) {
        group->addAction(action);
      }
    };

    addMenu(trKey("&File"), {&newLayout, &openLayout, &save, &saveAs, &reload, &exportCpp, &exportC, &updateSources, &quit});
    editMenuIndex = static_cast<int>(menu.menus().size());
    addMenu(trKey("&Edit"), {&undo, &redo, &remove, &spring, &snap, &textFile.action()});
    addMenu(trKey("&View"), {&designMode, &connections, &buddies, &tabOrder, &preview, &resourceModeAction, &widgets, &json, &vsync});
#if GLACIER_DEV_LAYOUTS
    editModes.triggered.connect([this](bool) {
      editToolbar(modes);
    });

    editTools.triggered.connect([this](bool) {
      editToolbar(tools);
    });

    editFiles.triggered.connect([this](bool) {
      editToolbar(files);
    });
#endif
    addMenu(trKey("&Help"), {&help, &about});
#ifdef __APPLE__
    const std::string command = "Cmd+";
#else
    const std::string command = "Ctrl+";
#endif
    newLayout.setShortcut(command + "N");
    openLayout.setShortcut(command + "O");
    save.setShortcut(command + "S");
    saveAs.setShortcut(command + "Shift+S");
    undo.setShortcut(command + "Z");
    redo.setShortcut(command + "Shift+Z");
    retranslate();
    translationChange = translations().changed.connectScoped([this] {
      retranslate();
    });

    editor.sourceChanged.connect([this](std::string_view text) {
      message = text == saved ? "" : tr("Unsaved changes");
    });

    newLayout.triggered.connect([this](bool) {
      guardLayout([this] {
        owner.setDocument("[]");
      });
    });

    openLayout.triggered.connect([this](bool) {
      choose(false);
    });

    save.triggered.connect([this](bool) {
      if (resourceMode) {
        saveResource();
      } else {
        saveLayout();
      }
    });

    saveAs.triggered.connect([this](bool) {
      choose(true);
    });

    reload.triggered.connect([this](bool) {
      guardLayout([this] {
        load(file);
      });
    });

    quit.triggered.connect([this](bool) {
      requestClose();
    });

    documentDialog.accepted.connect([this] {
      auto target = documentDialog.selectedPath();
      if (savingAs) {
        if (target.extension() != ".json") {
          prompt.inform(tr("Save layout"), tr("Choose a filename ending in .json"));
          continuation = {};
          return;
        }

        writeLayout(target);
      } else {
        guardLayout([this, target] {
          load(target);
        });
      }
    });

    documentDialog.rejected.connect([this] {
      continuation = {};
    });

    about.triggered.connect([this](bool) {
      prompt.inform(tr("GlacierUI Designer"), tr("Build forms with GlacierUI widgets, connect their properties and try them in Preview. Save a JSON layout or export a C or C++ source pair."));
    });

    help.triggered.connect([this](bool) {
      browser.open();
    });

    vsync.triggered.connect([&](bool) {
      if (!window.setVSync(vsync.isChecked())) {
        vsync.setChecked(!vsync.isChecked());
        message = tr("VSync setting unavailable");
      }
    });

    exportC.triggered.connect([&](bool) {
      exportLayout(false);
    });

    exportCpp.triggered.connect([&](bool) {
      exportLayout(true);
    });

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

    exportDialog.accepted.connect([&] {
      const auto& header = exportDialog.selectedPath();
      if (header.extension() != ".hpp" && header.extension() != ".h") {
        message = tr("Choose a .hpp or .h header for the source pair");
        return;
      }

      const auto source = SourcePair::sourcePath(header);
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
      } else if (!ec) {
        writePair(header);
      } else {
        message = ec.message();
      }
    });

    replaceSource.accepted.connect([&] {
      if (replaceSource.selectedPath().lexically_normal() == SourcePair::sourcePath(pendingHeader).lexically_normal()) {
        writePair(pendingHeader);
      } else {
        message = tr("Export cancelled. Both files must share a name.");
      }
    });
  }

  void retranslate() {
    for (auto* group : menu.menus()) {
      group->setTitle(tr(group->objectName()));
      for (auto* entry : group->actions()) {
        entry->setText(tr(entry->objectName()));
      }
    }

    designMode.setToolTip(tr("Place, move and resize widgets"));
    connections.setToolTip(tr("Drag from a widget to its target to connect them.\nRepeat a connection to remove it."));
    buddies.setToolTip(tr("Link a label to the control it describes."));
    tabOrder.setToolTip(tr("Choose the order in which Tab visits controls."));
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
    for (auto* bar : bars) {
      for (auto* action : bar->items()) {
        action->setText(tr(action->objectName()));
      }
    }

    propertyDock.setTitle(tr("Properties"));
    widgetDock.setTitle(tr("Widgets"));
  }

  void exportLayout(bool cpp) {
    FileDialog::Options options;
    options.mode = FileDialog::Mode::SaveFile;
    options.directory = file.parent_path();
    options.title = tr("Export layout source pair");
    auto name = file.stem();
    if (name.extension() == ".ui" || name.extension() == ".widget") {
      name = name.stem();
    }

    options.fileName = name;
    options.fileName += cpp ? ".hpp" : ".h";
    options.filters = {{tr("C++ source pair"), "*.hpp *.cpp"}, {tr("C source pair"), "*.h *.c"}};
    if (!cpp) {
      std::swap(options.filters[0], options.filters[1]);
    }

    exportDialog.open(std::move(options), &window);
  }

  void refreshPair() {
    const auto header = !placement && editor.isValid() ? pair.find(editor.sourceHeader()) : std::filesystem::path{};
    if (currentHeader == header) {
      return;
    }

    if (!currentHeader.empty()) {
      files.removeAction(&updateSources);
    }

    currentHeader = header;
    if (!currentHeader.empty()) {
      updateSources.setToolTip(trFormat("Regenerate {} and {}", pair.relativeHeader(header), SourcePair::sourcePath(header).filename().string()));
      files.addAction(&updateSources);
    }
  }

  void writePair(const std::filesystem::path& output, std::string symbol = {}) {
    if (placement) {
      return;
    }

    if (symbol.empty()) {
      symbol = output.stem().string();
    }

    for (auto& c : symbol) {
      if (!std::isalnum(static_cast<unsigned char>(c))) {
        c = '_';
      }
    }

    if (!guic::validSymbol(symbol)) {
      symbol = "ExportedLayout";
    }

    if (!compileLayoutPair(editor.source(), output, symbol, message)) {
      prompt.inform(tr("Source export failed"), message);
      return;
    }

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
    message = editor.source() != saved ? tr("Exported sources. Save the layout to keep your changes.")
                                       : trFormat("Updated {} and {}", output.filename().string(), SourcePair::sourcePath(output).filename().string());
  }

  bool layoutDirty() const {
    return editor.source() != saved;
  }

  void choose(bool writing) {
    savingAs = writing;
    FileDialog::Options options;
    options.directory = file.parent_path();
    options.title = writing ? tr("Save layout as") : tr("Open layout");
    options.filters = {{tr("Glacier layouts"), "*.json"}};
    if (writing) {
      options.mode = FileDialog::Mode::SaveFile;
      options.fileName = file.empty() ? "Untitled.ui.json" : file.filename();
    }

    documentDialog.open(std::move(options), &window);
  }

  bool load(fs::path path) {
    if (path.extension() == ".grc") {
      if (resources.dirty() || !resources.open(path)) {
        return false;
      }

      resourceMode = true;
      return true;
    }

    std::error_code ec;
    const bool found = fs::exists(path, ec);
    if (!found || ec) {
      prompt.inform(tr("Open layout"), tr("The selected file is unavailable."));
      return false;
    }

    std::optional<PlacementDocument> variant;
    std::string source;
    if (PlacementDocument::matches(path) && !variant.emplace().open(path, editor, source)) {
      prompt.inform(tr("Open layout"), tr("The placement does not match a readable sibling form."));
      return false;
    }

    owner.documentChanging.emit();
    const bool loaded = variant ? editor.openSource(std::move(source), variant->file()) : editor.load(path);
    if (!loaded && editor.isValid()) {
      prompt.inform(tr("Open layout"), std::string(editor.error()));
      return false;
    }

    placement = std::move(variant);
    resourceMode = false;
    exists = true;
    file = std::move(path);
    pair = SourcePair(file);
    saved = editor.source();
    if (!editor.isValid()) {
      message = std::string(editor.error());
      editor.setJsonVisible(true);
    } else {
      message.clear();
    }

    refreshPair();
    return true;
  }

  bool writeLayout(const fs::path& target) {
    auto done = std::exchange(continuation, {});
    if ((placement && target != file) || (!placement && PlacementDocument::matches(target))) {
      prompt.inform(tr("Save layout"), tr("Open the matching placement file before saving its arrangement."));
      return false;
    }

    if (placement) {
      if (!placement->save(editor, message)) {
        prompt.inform(tr("Save layout"), message);
        return false;
      }
    } else if (!editor.save(target)) {
      prompt.inform(tr("Save layout"), std::string(editor.error()));
      return false;
    }

    exists = true;
    file = target;
    pair = SourcePair(file);
    saved = editor.source();
    message = tr("Saved");
    refreshPair();
    owner.saved.emit(file);
    if (done) {
      done();
    }

    return true;
  }

  void saveLayout(std::function<void()> done = {}) {
    continuation = std::move(done);
    if (file.empty()) {
      choose(true);
    } else {
      writeLayout(file);
    }
  }

  bool saveResource() {
    if (resources.save()) {
      return true;
    }

    prompt.inform(tr("Save resources"), resources.message());
    return false;
  }

  void guardLayout(std::function<void()> next) {
    if (!layoutDirty()) {
      next();
      return;
    }

    std::function<void()> saveChanges;
    if (editor.isValid()) {
      saveChanges = [this, next] {
        saveLayout(next);
      };
    }
#if GLACIER_DEV_LAYOUTS
    if (liveSnapshot) {
      next = [this, proceed = std::move(next)] {
        editor.setSource(saved);
        proceed();
      };
    }
#endif
    prompt.ask(tr("Unsaved layout"),
               editor.isValid() ? trFormat("Save changes to {}?", file.empty() ? tr("Untitled") : file.filename().string())
                                : tr("This layout contains errors. Cancel to correct them or discard the changes."),
               std::move(saveChanges), std::move(next));
  }

  bool modal() const {
    return browser.isOpen() || textFile.isOpen() || documentDialog.isOpen() || prompt.isOpen() || exportDialog.isOpen() || replaceSource.isOpen() || resources.modal();
  }

  void requestClose() {
    if (modal() || finished) {
      return;
    }
#if GLACIER_DEV_LAYOUTS
    if (live) {
      closeAfterChild = true;
      live->requestClose();
      return;
    }
#endif
    closing = true;
    menu.closeMenus();
    guardLayout([this] {
      if (!resources.dirty()) {
        finished = true;
        return;
      }

      prompt.ask(
          tr("Unsaved resources"), trFormat("Save changes to {}?", resources.file().filename().string()),
          [this] {
            finished = saveResource();
          },
          [this] {
            finished = true;
          });
    });
  }

  void handle(const render::InputEvent& event, Rect viewport, float top) {
    using enum render::InputEventType;
    tips.handleEvent(event);
    if (event.type == Quit) {
      requestClose();
      return;
    }

    if (browser.isOpen()) {
      browser.handle(event, viewport);
      return;
    }

    if (prompt.isOpen()) {
      prompt.handle(event, viewport);
      return;
    }

    if (textFile.isOpen()) {
      textFile.handle(event, viewport);
      return;
    }

    for (auto* dialog : {&documentDialog, &replaceSource, &exportDialog}) {
      if (dialog->isOpen()) {
        dialog->handle(event, viewport);
        return;
      }
    }

    if (resources.modal()) {
      resources.handle(event);
      return;
    }

    if (!propertyDock.isFloating() && inspector.isPopupVisible() && inspector.handleEvent(event)) {
      return;
    }

    const Vec2 point{event.x, event.y};
    const bool editing = menu.openMenuIndex() == editMenuIndex;
    if (menu.handleEvent(event) || menu.openMenuIndex() >= 0) {
      if (!editing && menu.openMenuIndex() == editMenuIndex) {
        textFile.prepare(exists ? file : fs::path{}, !resourceMode && !placement);
      }

      return;
    }

    if (event.type == KeyNew) {
      newLayout.trigger();
      return;
    }

    if (event.type == KeyOpen) {
      openLayout.trigger();
      return;
    }

    if (event.type == KeySave) {
      (event.shift ? saveAs : save).trigger();
      return;
    }

    if (resourceMode && (event.type != MouseDown || point.y >= top)) {
      if (event.type == MouseMove) {
        modes.handleMouseMove(point);
      }

      resources.handle(event);
      return;
    }

    if (event.type == MouseMove) {
      for (auto* bar : bars) {
        bar->handleMouseMove(point);
      }
    }

    if (event.type == MouseDown && event.button == 1 && point.y < top) {
      for (auto* bar : bars) {
        if ((!resourceMode || bar == &modes) && bar->geometry().contains(point)) {
          bar->handleClick(point);
          break;
        }
      }

      return;
    }

    if (!resourceMode && !docks.handleEvent(event)) {
      route(nullptr, event);
    }
  }

  void route(dock::DockWidget* source, const render::InputEvent& event) {
    const auto active = [&](dock::DockWidget& dock) {
      return source ? source == &dock : !dock.isFloating() && docks.isDockActive(&dock);
    };

    if (active(propertyDock) && inspector.handleEvent(event)) {
      return;
    }

    if (active(widgetDock) && palette.handleEvent(event)) {
      return;
    }

    if (!source || source == &widgetDock) {
      editor.handleEvent(event);
    }
  }

  bool frame(render::Renderer& renderer, const Theme& theme, bool present) {
    if (finished) {
      return false;
    }

    if (!windows) {
      windows = std::make_unique<dock::WindowManager>(renderer.device());
      docks.setWindowManager(windows.get());
#if GLACIER_DEV_LAYOUTS
      if (&window == &renderer.window()) {
        auto* dev = menu.addMenu(trKey("&Developer"));
        for (auto* action : {&editModes, &editTools, &editFiles}) {
          dev->addAction(action);
        }
      }
#endif
    }

    constexpr auto translationInterval = std::chrono::milliseconds(500);
    const auto start = Clock::now();
    if (start >= nextTranslationCheck) {
      (void)translations().poll();
      refreshPair();
      nextTranslationCheck = start + translationInterval;
    }

    const auto metrics = window.displayMetrics();
    propertyDock.setVisible(!resourceMode && editor.mode() == LayoutEditor::Mode::Design);
    widgetDock.setVisible(!resourceMode && editor.paletteRequested());

    const auto& path = resourceMode ? resources.file() : file;
    const auto name = path.empty() ? (resourceMode ? tr("Resources") : tr("Untitled")) : path.filename().string();
    const auto caption = name + ((resourceMode ? resources.dirty() : layoutDirty()) ? " *" : "") + " — " + tr("GlacierUI Layout Editor") + (!resourceMode && !message.empty() ? " — " + message : "");
    if (title != caption) {
      title = caption;
      window.setTitle(title);
    }

    const std::array modeActions{&designMode, &connections, &buddies, &tabOrder, &preview};
    (resourceMode ? &resourceModeAction : modeActions[static_cast<size_t>(editor.mode())])->setChecked(true);
    undo.setEnabled(editor.canUndo());
    redo.setEnabled(editor.canRedo());
    snap.setChecked(editor.mode() == LayoutEditor::Mode::Design && editor.snapToGrid());
    widgets.setChecked(editor.paletteRequested());
    json.setChecked(editor.isJsonVisible());
    for (auto* action : {&snap, &widgets, &spring}) {
      action->setEnabled(editor.mode() == LayoutEditor::Mode::Design && editor.isValid());
    }

    remove.setEnabled(editor.designMode() && editor.selectedIndex() >= 0);
    float x = 0;

    const auto width = metrics.logicalViewportWidth();
    const auto height = metrics.logicalViewportHeight();
    menu.setGeometry({0, 0, width, menu.sizeHint().height});
    float rowHeight = 0;
    float y = menu.geometry().bottom() + 5;
    for (auto* bar : bars) {
      const auto size = bar->sizeHint();
      if (x > 0 && x + size.width > width) {
        x = 0;
        y += rowHeight;
        rowHeight = 0;
      }

      rowHeight = util::max(rowHeight, size.height);
      bar->setGeometry({x, y, bar == &files ? width - x : size.width, size.height});
      x += size.width;
    }

    const float top = resourceMode ? modes.geometry().bottom() : y + rowHeight;
    if (resourceMode) {
      resources.layout({0, top, width, util::max(0.f, height - top)});
    } else {
      docks.layout({0, top, width, util::max(0.f, height - top)});
    }

    exportCpp.setEnabled(!resourceMode && !placement && editor.isValid());
    exportC.setEnabled(exportCpp.isEnabled());
    updateSources.setEnabled(exportCpp.isEnabled() && !currentHeader.empty());
    reload.setEnabled(!resourceMode && exists);
    save.setEnabled(resourceMode ? !resources.file().empty() : editor.isValid());
    saveAs.setEnabled(!resourceMode && !placement && editor.isValid());
    if (resourceMode) {
      for (auto* action : {&undo, &redo, &remove, &spring, &snap, &widgets, &json}) {
        action->setEnabled(false);
      }
    }

    json.setEnabled(!resourceMode);
    inspector.pollPopupEvents();
    textFile.poll();
    documentDialog.poll();
    exportDialog.poll();
    replaceSource.poll();
    const Rect viewport{0, 0, width, height};
    render::InputEvent event{};
    while (!finished && window.pollEvent(event)) {
      handle(event, viewport, top);
    }

    if (finished) {
      return false;
    }

    if (closing && !modal()) {
      closing = false;
    }

    if (!resourceMode && !modal()) {
      docks.pollFloatingWindowEvents([this](dock::DockWidget* dock, const auto& e) {
        route(dock, e);
      });
    }

    timing.ready = Clock::now();
    renderer.beginFrame(window, theme);
    menu.render(renderer, theme);
    if (resourceMode) {
      modes.render(renderer, theme);
      resources.render(renderer, theme);
    } else {
      for (auto* bar : bars) {
        bar->render(renderer, theme);
      }

      docks.render(renderer, theme);
    }

    menu.renderOpenPopup(renderer, theme);
    documentDialog.render(renderer, theme);
    exportDialog.render(renderer, theme);
    replaceSource.render(renderer, theme);
    textFile.render(renderer, theme, viewport);
    prompt.render(renderer, theme, viewport);
    browser.render(renderer, theme, viewport);
    if (!modal() && menu.openMenuIndex() < 0) {
      if (resourceMode) {
        tips.track(modes);
        resources.trackToolTips(tips);
      } else {
        tips.track(editor);
        for (auto* bar : bars) {
          tips.track(*bar);
        }
      }
    }

    tips.render(renderer, theme, viewport);
    timing.drawn = Clock::now();
    renderer.endFrame(window, present);
    if (!resourceMode) {
      docks.renderFloatingWindows(renderer, theme);
    }
#if GLACIER_DEV_LAYOUTS
    if (live) {
      if (!live->update(renderer, theme, present)) {
        live.reset();
        windows->removeWindow(child);
        child = nullptr;
        if (closeAfterChild) {
          requestClose();
        }

        closeAfterChild = false;
      } else if (!live->closePending()) {
        closeAfterChild = false;
      }
    }
#endif
    return true;
  }
};

DesignerWindow::DesignerWindow(render::RenderWindow& window)
: m_impl(std::make_unique<Impl>(*this, window)) {}

DesignerWindow::~DesignerWindow() = default;

bool DesignerWindow::open(const fs::path& path) {
  if (modified()) {
    return false;
  }

  std::error_code ec;
  if (!path.empty() && (path.extension() == ".grc" || fs::exists(path, ec) || ec)) {
    return m_impl->load(path);
  }

  setDocument("[]");
  m_impl->file = path;
  m_impl->pair = SourcePair(path);
  return true;
}

void DesignerWindow::setDocument(std::string source) {
  documentChanging.emit();
  auto& d = *m_impl;
  d.resourceMode = false;
  d.file.clear();
  d.placement.reset();
  d.pair = SourcePair(fs::path{});
  d.exists = false;
  d.editor.setSource(std::move(source));
  d.saved = d.editor.source();
  d.message = tr("New layout");
  d.refreshPair();
}

void DesignerWindow::addHelpPage(std::string id, std::string markdown) {
  m_impl->browser.addPage(std::move(id), std::move(markdown));
}

bool DesignerWindow::addHelpFile(std::string id, const fs::path& file) {
  return m_impl->browser.addFile(std::move(id), file);
}

void DesignerWindow::markClean() {
  m_impl->saved = m_impl->editor.source();
  m_impl->message.clear();
}

bool DesignerWindow::save() {
  auto& state = *m_impl;
  if (state.resourceMode) {
    return state.saveResource();
  }

  return !state.file.empty() && state.editor.isValid() && state.writeLayout(state.file);
}

void DesignerWindow::requestClose() {
  m_impl->requestClose();
}

bool DesignerWindow::modified() const {
  return m_impl->layoutDirty() || m_impl->resources.dirty();
}

bool DesignerWindow::closePending() const {
  return m_impl->closing;
}

LayoutEditor& DesignerWindow::editor() {
  return m_impl->editor;
}

const fs::path& DesignerWindow::file() const {
  return m_impl->file;
}

bool DesignerWindow::update(render::Renderer& renderer, const Theme& theme, bool present) {
  return m_impl->frame(renderer, theme, present);
}

DesignerWindow::Timing DesignerWindow::timing() const {
  return m_impl->timing;
}
} // namespace glacier
