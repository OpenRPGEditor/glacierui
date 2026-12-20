#include "glacier/core/CommandLineParser.hpp"
#include "glacier/util/Math.hpp"
#include <array>
#include <fstream>
#include <iostream>
// GlacierUI Standard Widget Gallery & Docking Showcase
//
// Standard IDE / Widget Gallery layout used by Qt Widgets Gallery, GTK4 Widget
// Factory, and Dear ImGui Demo:
//   - Top:    MenuBar (File/View/Tools/Help) + ToolBar
//   - Left:   DockWidget ("Hierarchy") containing a TreeView
//   - Center: TabWidget showcasing Controls (GroupBox, Label, LineEdit, CheckBox,
//             Slider, ComboBox, SpinBox, DoubleSpinBox, ProgressBar, PushButton),
//             Data & Views (Splitter with TableView + ScrollArea), and Theme/Docks
//   - Right:  DockWidget ("Inspector") detachable into a floating OS window via WindowManager
//   - Bottom: DockWidget ("Console") + StatusBar
//   - Modal:  Dialog overlay ("About GlacierUI")
//
// Uses zero SDL3 headers; runs interactively when SDL3 is found and headlessly otherwise.

#include "glacier/Glacier.hpp"

#include <algorithm>
#include <iostream>
#include <string>
#include <vector>

namespace {

void popBackUtf8(std::string& s) {
  while (!s.empty()) {
    const unsigned char c = static_cast<unsigned char>(s.back());
    s.pop_back();
    if ((c & 0xC0u) != 0x80u) {
      break;
    }
  }
}

} // namespace

int main(int argc, char** argv) try {
  using namespace glacier;

  CommandLineParser cli("glacier_demo [options]");
  cli.add({"--screenshot", "Write a screenshot and exit", "FILE"});
  cli.add({"--gl", "Use OpenGL", "", false, "backend"});
  cli.add({"--vulkan", "Use Vulkan", "", false, "backend"});
  cli.add({"--dx11", "Use Direct3D 11", "", false, "backend"});
  cli.add({"--dx12", "Use Direct3D 12", "", false, "backend"});
  cli.add({"--glfw", "Use GLFW windows"});
  if (!cli.parse(argc, argv)) {
    std::cerr << cli.error() << "\nTry --help for usage.\n";
    return 2;
  }
  if (cli.has("--help")) {
    std::cout << cli.help();
    return 0;
  }
  if (!cli.positional().empty()) {
    std::cerr << "Unexpected argument " << cli.positional() << '\n';
    return 2;
  }
  Application app("GlacierUI Gallery", "GlacierUI", "0.5.0");
  SettingsManager settingsManager("demo.ini");
  settingsManager.load();

  render::RendererConfig config{};
  config.windowTitle = tr("GlacierUI — Standard Widget Gallery");
  config.initialWidth = 1280;
  config.initialHeight = 760;

  std::string screenshot;
#if defined(_WIN32) && !GLACIER_WITH_SDL3
  config.backend = render::BackendType::Direct3D11;
#endif
  screenshot = cli.value("--screenshot");
  if (cli.has("--gl"))
    config.backend = render::BackendType::OpenGL;
  if (cli.has("--vulkan"))
    config.backend = render::BackendType::Vulkan;
  if (cli.has("--dx11"))
    config.backend = render::BackendType::Direct3D11;
  if (cli.has("--dx12"))
    config.backend = render::BackendType::Direct3D12;
  if (cli.has("--glfw"))
    config.provider = render::WindowProvider::GLFW;
  render::Renderer renderer(config);
  bool systemColors = settingsManager.settings().value("theme") == "system";
  bool darkMode = settingsManager.settings().value("theme", "dark") != "light";
  bool animations = settingsManager.settings().value("animations", "1") != "0";
  bool dropShadows = settingsManager.settings().value("drop_shadows", "1") != "0";

  auto buildTheme = [&]() {
    Theme t = systemColors ? Theme::system() : darkMode ? Theme::glacier() : Theme::light();
    t.metrics.enableDropShadows = dropShadows;
    if (!animations) {
      t.metrics.transitionMs = 0.f;
    }
    return t;
  };
  Theme theme = buildTheme();

  // --- Root Chrome: MenuBar, ToolBar, StatusBar ---
  Window rootShell("GlacierUI Standard Widget Gallery", {0.0f, 0.0f, 1280.0f, 760.0f});
  rootShell.setTitle(tr("GlacierUI Standard Widget Gallery"));
  auto* menuBar = rootShell.emplaceChild<MenuBar>();
  auto* fileMenu = menuBar->addMenu("&File");
  fileMenu->setTitle(tr("&File"));
  auto* viewMenu = menuBar->addMenu("&View");
  viewMenu->setTitle(tr("&View"));
  auto* toolsMenu = menuBar->addMenu("&Tools");
  toolsMenu->setTitle(tr("&Tools"));
  auto* helpMenu = menuBar->addMenu("&Help");
  helpMenu->setTitle(tr("&Help"));

  auto* applyAction = rootShell.emplaceChild<Action>("&Apply");
  applyAction->setText(tr("&Apply"));
  auto* resetAction = rootShell.emplaceChild<Action>("&Reset");
  resetAction->setText(tr("&Reset"));
  auto* systemAction = rootShell.emplaceChild<Action>("Use &System Colors");
  systemAction->setText(tr("Use &System Colors"));
  auto* darkAction = rootShell.emplaceChild<Action>("Glacier");
  darkAction->setText(tr("Glacier"));
  auto* lightAction = rootShell.emplaceChild<Action>("Snowfield");
  lightAction->setText(tr("Snowfield"));
  ActionGroup palettes;
  for (auto* action : {darkAction, lightAction, systemAction}) {
    palettes.addAction(action);
  }
  (systemColors ? systemAction : darkMode ? darkAction : lightAction)->setChecked(true);
  darkAction->setDecoration(tr("Dark"));
  lightAction->setDecoration(tr("Light"));
  auto* themeAction = rootShell.emplaceChild<Action>("Toggle &Theme");
  themeAction->setText(tr("Toggle &Theme"));
  auto* shadowAction = rootShell.emplaceChild<Action>("Drop &Shadows");
  shadowAction->setText(tr("Drop &Shadows"));
  shadowAction->setCheckable(true);
  shadowAction->setChecked(dropShadows);
  auto* floatAction = rootShell.emplaceChild<Action>("&Float Dock");
  floatAction->setText(tr("&Float Dock"));
  auto* aboutAction = rootShell.emplaceChild<Action>("&About");
  aboutAction->setText(tr("&About"));

  const auto galleryIcon = [](const std::string& name) {
    const auto base = "assets/icons/" + name;
    const auto icon = Image::loadSVG(base + ".svg");
    return icon.isNull() ? Image::loadPNG(base + ".png") : icon;
  };
  applyAction->setIcon(galleryIcon("apply"));
  resetAction->setIcon(galleryIcon("reset"));
  floatAction->setIcon(galleryIcon("detach"));
  aboutAction->setIcon(galleryIcon("glacier"));
  fileMenu->addAction(applyAction);
  fileMenu->addAction(resetAction);
  viewMenu->addAction(darkAction);
  viewMenu->addAction(lightAction);
  viewMenu->addAction(systemAction);
  viewMenu->addAction(shadowAction);
  auto* animateAction = rootShell.emplaceChild<Action>("UI Animations");
  animateAction->setText(tr("UI Animations"));
  animateAction->setCheckable(true);
  animateAction->setChecked(animations);
  viewMenu->addAction(animateAction);
  auto animationConnection = animateAction->triggered.connectScoped([&](bool enabled) {
    animations = enabled;
    theme = buildTheme();
    settingsManager.settings().setValue("animations", enabled ? "1" : "0");
    (void)settingsManager.save();
  });
  systemAction->setDecoration(aboutAction->icon());
  toolsMenu->addAction(floatAction);
  helpMenu->addAction(aboutAction);

  auto* toolBar = rootShell.emplaceChild<ToolBar>();
  toolBar->setMovable(true);
  toolBar->setObjectName("Gallery tools");
  toolBar->addAction(applyAction);
  toolBar->addAction(resetAction);
  toolBar->addSeparator();
  toolBar->addAction(themeAction);
  toolBar->addAction(shadowAction);
  toolBar->addSeparator();
  toolBar->addAction(floatAction);
  toolBar->addAction(aboutAction);

  auto* statusBar = rootShell.emplaceChild<StatusBar>();
  statusBar->showMessage(tr("Ready"));
  statusBar->setSections({std::string(renderer.device().deviceName()), "Noto Sans", "HarfBuzz"});

  // --- Multi-Window & Multi-Zone Docking Manager ---
  dock::WindowManager windowManager(renderer.device());
  dock::DockManager dockManager(&windowManager);
  auto* borderAction = rootShell.emplaceChild<Action>("System Dock Borders");
  borderAction->setText(tr("System Dock Borders"));
  borderAction->setCheckable(true);
  borderAction->setChecked(settingsManager.settings().value("dock_borders", "1") != "0");
  dockManager.setFloatingWindowBorders(borderAction->isChecked());
  viewMenu->addAction(borderAction);
  auto borderConnection = borderAction->triggered.connectScoped([&](bool enabled) {
    dockManager.setFloatingWindowBorders(enabled);
    settingsManager.settings().setValue("dock_borders", enabled ? "1" : "0");
    (void)settingsManager.save();
  });

  // Left Dock: Hierarchy TreeView
  dock::DockWidget hierarchyDock("Hierarchy");
  hierarchyDock.setTitle(tr("Hierarchy"));
  auto* hierarchyTree = hierarchyDock.emplaceChild<TreeView>();
  auto& sceneRoot = hierarchyTree->addRootItem(tr("Scene"));
  sceneRoot.children.push_back(TreeNode{"GlacierHero", true, {}});
  sceneRoot.children.back().icon = aboutAction->icon();
  sceneRoot.children.push_back(TreeNode{"MainCamera", true, {}});
  sceneRoot.children.push_back(TreeNode{"SunLight", true, {}});
  sceneRoot.children.push_back(TreeNode{"SnowParticles", true, {}});
  hierarchyTree->setSelectedRow(1);
  hierarchyDock.setContentWidget(hierarchyTree);

  // Right Dock: Inspector (detachable into floating secondary OS window)
  dock::DockWidget inspectorDock("Inspector");
  inspectorDock.setTitle(tr("Inspector"));
  auto* inspectorBox = inspectorDock.emplaceChild<Widget>();
  auto* inspectorLayout = inspectorBox->setLayout<VBoxLayout>();
  inspectorLayout->setMargins(Margins::uniform(8.0f));
  inspectorLayout->setSpacing(6.0f);
  auto* inspDevice = inspectorBox->emplaceChild<Label>(trFormat("Device: {}", renderer.device().deviceName()));
  auto* inspFont = inspectorBox->emplaceChild<Label>(tr("Font: Noto Sans"));
  auto* inspDockBtn = inspectorBox->emplaceChild<PushButton>(tr("Detach / Redock"));
  inspectorLayout->addWidget(inspDevice);
  inspectorLayout->addWidget(inspFont);
  inspectorLayout->addWidget(inspDockBtn);
  inspectorLayout->addStretch(1);
  inspectorDock.setContentWidget(inspectorBox);

  // Bottom Dock: Console Log
  dock::DockWidget consoleDock("Console");
  consoleDock.setTitle(tr("Console"));
  auto* consoleLog = consoleDock.emplaceChild<Label>(tr("Ready"));
  consoleDock.setContentWidget(consoleLog);

  // --- Central Area: Standard TabWidget Gallery ---
  auto* centralTabs = rootShell.emplaceChild<TabWidget>();

  // Tab 1: Controls
  auto* controlsViewport = centralTabs->emplaceChild<ScrollArea>();
  auto* controlsPage = controlsViewport->emplaceChild<Widget>();
  auto* controlsLayout = controlsPage->setLayout<VBoxLayout>();
  controlsLayout->setMargins(Margins::uniform(12.0f));
  controlsLayout->setSpacing(10.0f);

  auto* formGroup = controlsPage->emplaceChild<GroupBox>(tr("Entity Inspector"));
  auto* formGrid = formGroup->setLayout<GridLayout>();
  formGrid->setMargins(Margins::uniform(12.0f));
  formGrid->setSpacing(8.0f);

  auto* nameLbl = formGroup->emplaceChild<Label>(tr("Name:"));
  auto* nameEdit = formGroup->emplaceChild<LineEdit>("GlacierHero");
  nameEdit->setPlaceholderText(tr("Enter entity name..."));

  auto* activeLbl = formGroup->emplaceChild<Label>(tr("State:"));
  auto* activeCheck = formGroup->emplaceChild<CheckBox>(tr("Active & Visible"));
  activeCheck->setChecked(true);

  auto* scaleLbl = formGroup->emplaceChild<Label>(tr("Scale:"));
  auto* scaleSlider = formGroup->emplaceChild<Slider>(.75f, 2.5f, renderer.window().userScale());

  scaleSlider->setSingleStep(.05f);
  auto* modeLbl = formGroup->emplaceChild<Label>(tr("Physics:"));
  auto* modeCombo = formGroup->emplaceChild<ComboBox>();
  modeCombo->addItem(tr("Static"));
  modeCombo->addItem(tr("Dynamic"));
  modeCombo->addItem(tr("Kinematic"));
  modeCombo->setCurrentIndex(1);

  auto* countLbl = formGroup->emplaceChild<Label>(tr("Instances:"));
  auto* countSpin = formGroup->emplaceChild<SpinBox>(1, 100, 4);

  auto* massLbl = formGroup->emplaceChild<Label>(tr("Mass (kg):"));
  auto* massSpin = formGroup->emplaceChild<DoubleSpinBox>(0.1, 500.0, 12.5);
  massSpin->setSingleStep(0.5);

  auto* loadLbl = formGroup->emplaceChild<Label>(tr("Build Progress:"));
  auto* loadBar = formGroup->emplaceChild<ProgressBar>(0.0f, 100.0f, 68.0f);

  auto* farsiLbl = formGroup->emplaceChild<Label>(tr("Farsi (RTL):"));
  auto* farsiEdit = formGroup->emplaceChild<LineEdit>("سلام گلیشیر");
  farsiEdit->setPlaceholderText(tr("Farsi / Persian RTL text..."));

  auto* jpLbl = formGroup->emplaceChild<Label>(tr("Japanese:"));
  auto* jpEdit = formGroup->emplaceChild<LineEdit>("こんにちは氷河UI");
  jpEdit->setPlaceholderText(tr("Japanese text..."));
  auto* sinhalaLabel = formGroup->emplaceChild<Label>(tr("Sinhala:"));
  auto* sinhalaEdit = formGroup->emplaceChild<LineEdit>("ආයුබෝවන්! ශ්‍රී ලංකාව • සිංහල භාෂාව");

  formGrid->addWidget(nameLbl, 0, 0);
  formGrid->addWidget(nameEdit, 0, 1);
  formGrid->addWidget(activeLbl, 1, 0);
  formGrid->addWidget(activeCheck, 1, 1);
  formGrid->addWidget(scaleLbl, 2, 0);
  formGrid->addWidget(scaleSlider, 2, 1);
  formGrid->addWidget(modeLbl, 3, 0);
  formGrid->addWidget(modeCombo, 3, 1);
  formGrid->addWidget(countLbl, 4, 0);
  formGrid->addWidget(countSpin, 4, 1);
  formGrid->addWidget(massLbl, 5, 0);
  formGrid->addWidget(massSpin, 5, 1);
  formGrid->addWidget(loadLbl, 6, 0);
  formGrid->addWidget(loadBar, 6, 1);
  formGrid->addWidget(farsiLbl, 7, 0);
  formGrid->addWidget(farsiEdit, 7, 1);
  formGrid->addWidget(jpLbl, 8, 0);
  formGrid->addWidget(jpEdit, 8, 1);
  formGrid->addWidget(sinhalaLabel, 9, 0);
  formGrid->addWidget(sinhalaEdit, 9, 1);

  TextShaper shaper;
  const ShapedRun faRun = shaper.shape(farsiEdit->text(), theme.metrics.fontSize);
  const ShapedRun jpRun = shaper.shape(jpEdit->text(), theme.metrics.fontSize);
  consoleLog->setText(trFormat("Ready | Farsi={}/{}g | JP={}/{}g | HB={}", textDirectionName(faRun.direction), faRun.glyphs.size(), textScriptName(jpRun.script), jpRun.glyphs.size(),
                               TextShaper::isHarfBuzzAvailable() ? tr("ON") : tr("Fallback")));

  auto* buttonBar = controlsPage->emplaceChild<Widget>();
  auto* buttonRow = buttonBar->setLayout<HBoxLayout>();
  buttonRow->setMargins(Margins::uniform(0.0f));
  buttonRow->setSpacing(8.0f);

  auto* applyBtn = buttonBar->emplaceChild<PushButton>(tr("Apply"));
  auto* resetBtn = buttonBar->emplaceChild<PushButton>(tr("Reset"));
  auto* themeBtn = buttonBar->emplaceChild<PushButton>(tr("Toggle Theme"));
  auto* shadowBtn = buttonBar->emplaceChild<PushButton>(tr("Drop Shadows"));
  auto* dialogBtn = buttonBar->emplaceChild<PushButton>(tr("About"));
  applyBtn->setIcon(applyAction->icon());
  resetBtn->setIcon(resetAction->icon());
  inspDockBtn->setIcon(floatAction->icon());
  dialogBtn->setIcon(aboutAction->icon());
  buttonRow->addWidget(applyBtn);
  buttonRow->addWidget(resetBtn);
  buttonRow->addStretch(1);
  buttonRow->addWidget(themeBtn);
  buttonRow->addWidget(shadowBtn);
  buttonRow->addWidget(dialogBtn);

  controlsLayout->addWidget(formGroup, 1);
  controlsLayout->addWidget(buttonBar);

  // Tab 2: Data & Views (Splitter dividing TableView & ScrollArea)
  auto* dataPage = centralTabs->emplaceChild<Widget>();
  auto* dataLayout = dataPage->setLayout<VBoxLayout>();
  dataLayout->setMargins(Margins::uniform(10.0f));
  dataLayout->setSpacing(8.0f);

  auto* dataSplitter = dataPage->emplaceChild<Splitter>(Orientation::Horizontal);
  auto* tableView = dataSplitter->emplaceChild<TableView>();
  tableView->setHeaders({tr("Property"), tr("Value")});
  tableView->addRow({tr("Framework"), "GlacierUI"});
  tableView->addRow({tr("Renderer"), std::string(renderer.device().backendName())});
  tableView->addRow({tr("Flagship Font"), "Noto Sans"});
  tableView->addRow({tr("Corners"), tr("Rounded (4px)")});
  tableView->addRow({tr("Borders"), tr("Thin Gradient (1px)")});
  tableView->setSelectedRow(0);

  auto* scrollArea = dataSplitter->emplaceChild<ScrollArea>();
  auto* scrollContent = scrollArea->emplaceChild<Widget>();
  auto* scrollLayout = scrollContent->setLayout<VBoxLayout>();
  scrollLayout->setMargins(Margins::uniform(8.0f));
  scrollLayout->setSpacing(6.0f);
  std::vector<CheckBox*> layerCheckBoxes;
  layerCheckBoxes.reserve(8);
  for (int i = 1; i <= 8; ++i) {
    auto* layerCb = scrollContent->emplaceChild<CheckBox>(trFormat("Render Layer {}", i));
    layerCb->setChecked(i % 2 == 1);
    scrollLayout->addWidget(layerCb);
    layerCheckBoxes.push_back(layerCb);
  }
  scrollArea->setContentWidget(scrollContent);
  dataSplitter->setWidgets(tableView, scrollArea);
  dataSplitter->setRatio(0.55f);
  dataLayout->addWidget(dataSplitter, 1);

  // Tab 3: Theme & Multi-Window Docks
  auto* themePage = centralTabs->emplaceChild<Widget>();
  auto* themeLayout = themePage->setLayout<VBoxLayout>();
  themeLayout->setMargins(Margins::uniform(12.0f));
  themeLayout->setSpacing(8.0f);
  auto* themeInfo = themePage->emplaceChild<Label>(systemColors ? tr("Active Theme: System colors")
                                                   : darkMode   ? tr("Active Theme: Glacier Dark (Arctic Slate & Ice Cyan)")
                                                                : tr("Active Theme: Snowfield Light (Frosted Slate & Cerulean)"));
  auto* shadowInfo = themePage->emplaceChild<Label>(dropShadows ? tr("Drop Shadows: Enabled") : tr("Drop Shadows: Disabled"));
  auto* switchThemeBtn = themePage->emplaceChild<PushButton>(tr("Switch Theme"));
  auto* toggleShadowBtn = themePage->emplaceChild<PushButton>(tr("Toggle Drop Shadows"));
  auto* floatDockBtn = themePage->emplaceChild<PushButton>(tr("Float / Redock Inspector"));
  themeLayout->addWidget(themeInfo);
  themeLayout->addWidget(shadowInfo);
  themeLayout->addWidget(switchThemeBtn, 0, Alignment::Leading);
  themeLayout->addWidget(toggleShadowBtn, 0, Alignment::Leading);
  themeLayout->addWidget(floatDockBtn, 0, Alignment::Leading);
  themeLayout->addStretch(1);

  auto* audioPage = centralTabs->emplaceChild<Widget>();
  auto* audioLayout = audioPage->setLayout<VBoxLayout>();
  audioLayout->setMargins(Margins::uniform(18));
  audioLayout->setSpacing(10);
  auto* stereo = audioPage->emplaceChild<RadioButton>(tr("Stereo"));
  auto* mono = audioPage->emplaceChild<RadioButton>(tr("Mono"));
  stereo->setChecked(true);
  auto* volume = audioPage->emplaceChild<Dial>();
  auto* level = audioPage->emplaceChild<ScrollBar>(Orientation::Horizontal);
  auto* volumeLabel = audioPage->emplaceChild<Label>(tr("Volume"));
  auto volumeChanged = volume->valueChanged.connectScoped([&](float value) {
    level->setValue(value);
    volumeLabel->setText(trFormat("Volume   {}%", int(std::round(value))));
  });
  auto levelChanged = level->valueChanged.connectScoped([&](float value) { volume->setValue(value); });
  volume->setValue(65);
  audioLayout->addWidget(audioPage->emplaceChild<Label>(tr("Output channels")));
  audioLayout->addWidget(stereo, 0, Alignment::Leading);
  audioLayout->addWidget(mono, 0, Alignment::Leading);
  audioLayout->addWidget(volume, 0, Alignment::Center);
  audioLayout->addWidget(volumeLabel, 0, Alignment::Center);
  audioLayout->addWidget(level);
  audioLayout->addStretch(1);

  controlsViewport->setContentWidget(controlsPage);
  centralTabs->addTab(controlsViewport, tr("Controls"));
  centralTabs->addTab(dataPage, tr("Data & Views"));
  centralTabs->addTab(themePage, tr("Theme & Docks"));

  centralTabs->addTab(audioPage, tr("Audio"));
  dockManager.setCentralWidget(centralTabs);
  dockManager.addDockWidget(&hierarchyDock, dock::DockArea::Left);
  dockManager.addDockWidget(&inspectorDock, dock::DockArea::Right);
  dockManager.addDockWidget(&consoleDock, dock::DockArea::Bottom);

  // About Dialog overlay
  Dialog aboutDialog("About GlacierUI", {420.0f, 240.0f, 440.0f, 200.0f});
  aboutDialog.setTitle(tr("About GlacierUI"));
  aboutDialog.setOpen(false);
  DialogButtonBox aboutButtons;
  auto* dlgText = aboutDialog.emplaceChild<Label>(tr("GlacierUI — C++23 Qt-Style UI Framework"));
  auto* dlgClose = aboutDialog.emplaceChild<PushButton>(tr("Close"));

  dockManager.restoreLayout(settingsManager.settings());

  // Layout helper for root chrome + docked workspace
  auto layoutShell = [&](float winW, float winH) {
    rootShell.setGeometry({0.0f, 0.0f, winW, winH});
    menuBar->setGeometry({0.0f, 0.0f, winW, 26.0f});

    statusBar->setGeometry({0.0f, util::max(0.0f, winH - 24.0f), winW, 24.0f});
    const float toolTop = menuBar->geometry().bottom() + theme.metrics.framePaddingY;
    const Rect workspace{0, toolTop, winW, util::max(0.f, statusBar->geometry().y - toolTop)};
    dockManager.layout(util::rectInset(toolBar->layoutIn(workspace), Margins::uniform(theme.metrics.framePaddingY)));
    aboutDialog.layoutIn({0, 0, winW, winH}, {440, 200});
    auto dg = aboutDialog.contentsRect();
    dlgText->setGeometry({dg.x + 16, dg.y + 16, dg.width - 32, 32});
    aboutButtons.layout({dg.x + 16, dg.bottom() - 54, dg.width - 32, 40}, {nullptr, dlgClose, nullptr});
  };
  layoutShell(static_cast<float>(config.initialWidth), static_cast<float>(config.initialHeight));

  // --- Wire Signals ---
  auto updateStatus = [&]() {
    const auto status = trFormat("Entity={} | Active={} | Scale={:.2f} | Mode={} | N={} | Shadows={}", nameEdit->text(), activeCheck->isChecked() ? tr("Yes") : tr("No"), scaleSlider->value(),
                                 modeCombo->currentText(), countSpin->value(), dropShadows ? tr("On") : tr("Off"));
    statusBar->showMessage(status);
    consoleLog->setText(status);
  };

  auto changeTheme = [&](bool system) {
    systemColors = system;
    (system ? systemAction : darkMode ? darkAction : lightAction)->setChecked(true);
    theme = buildTheme();
    themeInfo->setText(systemColors ? tr("Active Theme: System colors")
                       : darkMode   ? tr("Active Theme: Glacier Dark (Arctic Slate & Ice Cyan)")
                                    : tr("Active Theme: Snowfield Light (Frosted Slate & Cerulean)"));
    settingsManager.settings().setValue("theme", systemColors ? "system" : darkMode ? "dark" : "light");
    (void)settingsManager.save();
    updateStatus();
  };

  auto toggleTheme = [&]() {
    if (!systemColors) {
      darkMode = !darkMode;
    }
    changeTheme(false);
  };
  auto darkConnection = darkAction->triggered.connectScoped([&](bool) {
    darkMode = true;
    changeTheme(false);
  });
  auto lightConnection = lightAction->triggered.connectScoped([&](bool) {
    darkMode = false;
    changeTheme(false);
  });
  auto systemConnection = systemAction->triggered.connectScoped(changeTheme);

  auto toggleShadows = [&]() {
    dropShadows = !dropShadows;
    shadowAction->setChecked(dropShadows);
    theme = buildTheme();
    shadowInfo->setText(dropShadows ? tr("Drop Shadows: Enabled") : tr("Drop Shadows: Disabled"));
    settingsManager.settings().setValue("drop_shadows", dropShadows ? "1" : "0");
    (void)settingsManager.save();
    updateStatus();
  };

  auto toggleFloatInspector = [&]() {
    if (inspectorDock.isFloating()) {
      dockManager.redockWidget(&inspectorDock, dock::DockArea::Right);
    } else {
      dockManager.floatDockWidget(&inspectorDock, {820.0f, 120.0f, 340.0f, 260.0f}, &windowManager);
    }
    layoutShell(renderer.window().displayMetrics().logicalViewportWidth(), renderer.window().displayMetrics().logicalViewportHeight());
    updateStatus();
  };

  auto c1 = applyBtn->clicked.connectScoped(updateStatus);
  auto c2 = resetBtn->clicked.connectScoped([&]() {
    nameEdit->setText("GlacierHero");
    activeCheck->setChecked(true);
    scaleSlider->setValue(1.f);
    modeCombo->setCurrentIndex(1);
    countSpin->setValue(4);
    massSpin->setValue(12.5);
    loadBar->setValue(68.0f);
    updateStatus();
  });
  auto c3 = themeBtn->clicked.connectScoped(toggleTheme);
  auto c4 = switchThemeBtn->clicked.connectScoped(toggleTheme);
  auto c5 = shadowBtn->clicked.connectScoped(toggleShadows);
  auto c6 = toggleShadowBtn->clicked.connectScoped(toggleShadows);
  auto c7 = dialogBtn->clicked.connectScoped([&]() { aboutDialog.setOpen(true); });
  auto c8 = dlgClose->clicked.connectScoped([&]() { aboutDialog.accept(); });
  auto c9 = floatDockBtn->clicked.connectScoped(toggleFloatInspector);
  auto c10 = inspDockBtn->clicked.connectScoped(toggleFloatInspector);
  auto c11 = activeCheck->toggled.connectScoped([&](bool) { updateStatus(); });
  auto c12 = scaleSlider->valueChanged.connectScoped([&](float v) {
    loadBar->setValue(v * 25.0f);
    if (!scaleSlider->isPressed()) {
      renderer.window().setUserScale(v);
    }
    updateStatus();
  });
  auto c13 = modeCombo->currentIndexChanged.connectScoped([&](int) { updateStatus(); });
  auto c14 = hierarchyTree->selectionChanged.connectScoped([&](int row) {
    const std::string_view label = hierarchyTree->rowLabel(row);
    if (!label.empty()) {
      nameEdit->setText(std::string(label));
      updateStatus();
    }
  });
  auto c15 = tableView->rowSelected.connectScoped([&](int row) {
    const auto msg = trFormat("DataView row {}: {} = {}", row, tableView->cellText(row, 0), tableView->cellText(row, 1));
    statusBar->showMessage(msg);
    consoleLog->setText(msg);
  });
  auto c16 = countSpin->valueChanged.connectScoped([&](int) { updateStatus(); });
  auto c17 = massSpin->valueChanged.connectScoped([&](double) { updateStatus(); });
  std::vector<ScopedConnection> layerConnections;
  layerConnections.reserve(layerCheckBoxes.size());
  for (auto* cb : layerCheckBoxes) {
    layerConnections.push_back(cb->toggled.connectScoped([&, cb](bool checked) {
      const std::string msg = std::string(cb->text()) + (checked ? " enabled" : " disabled");
      statusBar->showMessage(msg);
      consoleLog->setText(msg);
    }));
  }

  applyAction->setShortcut("Ctrl+S");
  resetAction->setShortcut("Ctrl+R");
  auto a1 = applyAction->triggered.connectScoped([&](bool) { updateStatus(); });
  auto a2 = resetAction->triggered.connectScoped([&](bool) { resetBtn->click(); });
  auto a3 = themeAction->triggered.connectScoped([&](bool) { toggleTheme(); });
  auto a4 = shadowAction->triggered.connectScoped([&](bool) { toggleShadows(); });
  auto a5 = floatAction->triggered.connectScoped([&](bool) { toggleFloatInspector(); });
  auto a6 = aboutAction->triggered.connectScoped([&](bool) { aboutDialog.setOpen(true); });

  LineEdit* focusedEdit = nullptr;
  auto setFocusedEdit = [&](LineEdit* next) {
    if (focusedEdit == next) {
      return;
    }
    if (focusedEdit) {
      focusedEdit->setFocused(false);
    }
    focusedEdit = next;
    if (focusedEdit) {
      focusedEdit->setFocused(true);
    }
  };

  auto clearAllPressed = [&]() {
    applyBtn->setPressed(false);
    resetBtn->setPressed(false);
    themeBtn->setPressed(false);
    shadowBtn->setPressed(false);
    dialogBtn->setPressed(false);
    switchThemeBtn->setPressed(false);
    toggleShadowBtn->setPressed(false);
    floatDockBtn->setPressed(false);
    inspDockBtn->setPressed(false);
    dlgClose->setPressed(false);
    activeCheck->setPressed(false);
    scaleSlider->setPressed(false);
    modeCombo->setPressed(false);
    countSpin->setPressed(false);
    massSpin->setPressed(false);
    for (auto* cb : layerCheckBoxes) {
      cb->setPressed(false);
    }
    dataSplitter->handleMouseUp();
  };

  auto updateHoverStates = [&](const Vec2& mp) {
    const bool modalOpen = aboutDialog.isOpen();
    dlgClose->setHovered(modalOpen && util::rectContainsPoint(dlgClose->geometry(), mp));
    if (modalOpen) {
      return;
    }

    (void)menuBar->handleMouseMove(mp);
    if (!toolBar->isFloating()) {
      (void)toolBar->handleMouseMove(mp);
    }
    if (dockManager.isDockActive(&hierarchyDock) && !hierarchyDock.isFloating()) {
      (void)hierarchyTree->handleMouseMove(mp);
    }

    if (dockManager.isDockActive(&inspectorDock) && !dockManager.hasNativeFloatingWindow(&inspectorDock)) {
      inspDockBtn->setHovered(util::rectContainsPoint(inspDockBtn->geometry(), mp));
    }

    const int tab = centralTabs->currentIndex();
    for (auto* control : std::array<Widget*, 4>{stereo, mono, volume, level}) {
      control->setHovered(tab == 3 && control->geometry().contains(mp));
    }
    const bool onTab0 = tab == 0 && controlsViewport->geometry().contains(mp);
    nameEdit->setHovered(onTab0 && util::rectContainsPoint(nameEdit->geometry(), mp));
    activeCheck->setHovered(onTab0 && util::rectContainsPoint(activeCheck->geometry(), mp));
    scaleSlider->setHovered(onTab0 && util::rectContainsPoint(scaleSlider->hitRect(), mp));
    modeCombo->setHovered(onTab0 && util::rectContainsPoint(modeCombo->geometry(), mp));
    if (onTab0) {
      (void)countSpin->handleMouseMove(mp);
      (void)massSpin->handleMouseMove(mp);
    } else {
      countSpin->setHovered(false);
      massSpin->setHovered(false);
    }
    farsiEdit->setHovered(onTab0 && util::rectContainsPoint(farsiEdit->geometry(), mp));
    jpEdit->setHovered(onTab0 && util::rectContainsPoint(jpEdit->geometry(), mp));
    sinhalaEdit->setHovered(onTab0 && sinhalaEdit->geometry().contains(mp));
    applyBtn->setHovered(onTab0 && util::rectContainsPoint(applyBtn->geometry(), mp));
    resetBtn->setHovered(onTab0 && util::rectContainsPoint(resetBtn->geometry(), mp));
    themeBtn->setHovered(onTab0 && util::rectContainsPoint(themeBtn->geometry(), mp));
    shadowBtn->setHovered(onTab0 && util::rectContainsPoint(shadowBtn->geometry(), mp));
    dialogBtn->setHovered(onTab0 && util::rectContainsPoint(dialogBtn->geometry(), mp));

    const bool onTab1 = (tab == 1);
    if (onTab1) {
      (void)dataSplitter->handleMouseMove(mp);
      (void)tableView->handleMouseMove(mp);
      const bool inScroll = util::rectContainsPoint(scrollArea->geometry(), mp);
      for (auto* cb : layerCheckBoxes) {
        cb->setHovered(inScroll && util::rectContainsPoint(cb->geometry(), mp));
      }
    } else {
      tableView->clearHover();
      dataSplitter->setHovered(false);
      for (auto* cb : layerCheckBoxes) {
        cb->setHovered(false);
      }
    }

    const bool onTab2 = (tab == 2);
    switchThemeBtn->setHovered(onTab2 && util::rectContainsPoint(switchThemeBtn->geometry(), mp));
    toggleShadowBtn->setHovered(onTab2 && util::rectContainsPoint(toggleShadowBtn->geometry(), mp));
    floatDockBtn->setHovered(onTab2 && util::rectContainsPoint(floatDockBtn->geometry(), mp));
  };

  AbstractSlider* draggingControl = nullptr;
  FocusChain focus(*centralTabs);
  bool draggingSlider = false;
  Vec2 lastMousePos{};
  auto handleInput = [&](const render::InputEvent& ev) {
    if (aboutDialog.isOpen() && ev.type != render::InputEventType::Resize && ev.type != render::InputEventType::DpiChanged) {
      using enum render::InputEventType;
      if (aboutDialog.handleMove(ev, rootShell.geometry())) {
        return;
      }
      if (ev.type == MouseMove) {
        dlgClose->setHovered(dlgClose->geometry().contains({ev.x, ev.y}));
      }
      if (ev.type == KeyEscape) {
        aboutDialog.reject();
      }
      if (ev.type == KeyEnter || (ev.type == MouseDown && ev.button == 1 && dlgClose->geometry().contains({ev.x, ev.y}))) {
        dlgClose->click();
      }
      return;
    }
    if (modeCombo->handlePopupEvent(ev)) {
      return;
    }
    if (draggingControl) {
      using enum render::InputEventType;
      if (ev.type == MouseMove && ev.leftButtonHeld != false) {
        draggingControl->setValueFromPoint({ev.x, ev.y});
        return;
      }
      if (ev.type == MouseUp || ev.type == FocusLost || ev.type == KeyEscape || ev.leftButtonHeld == false) {
        draggingControl->setPressed(false);
        draggingControl = nullptr;
        return;
      }
    }
    if (draggingSlider) {
      using enum render::InputEventType;
      if (ev.type == KeyEscape || ev.type == FocusLost || (ev.type == MouseMove && ev.leftButtonHeld == false)) {
        scaleSlider->setValue(renderer.window().userScale());
        draggingSlider = false;
        clearAllPressed();
        return;
      }
      if (ev.type == MouseMove || (ev.type == MouseUp && ev.button == 1)) {
        scaleSlider->setValueFromPosition(ev.x);
        if (ev.type == MouseUp) {
          draggingSlider = false;
          clearAllPressed();
          renderer.window().setUserScale(scaleSlider->value());
          const auto& metrics = renderer.window().displayMetrics();
          layoutShell(metrics.logicalViewportWidth(), metrics.logicalViewportHeight());
        }
        return;
      }
      if (ev.type == MouseDown || ev.type == MouseWheel || ev.type == MouseUp) {
        return;
      }
    }
    if (!aboutDialog.isOpen() && menuBar->handleKey(ev)) {
      return;
    }
    if (!aboutDialog.isOpen() && menuBar->openMenuIndex() < 0 && (toolBar->handleEvent(renderer, ev) || dockManager.handleEvent(ev))) {
      return;
    }
    if (ev.type == render::InputEventType::Resize || ev.type == render::InputEventType::DpiChanged) {
      layoutShell(renderer.window().displayMetrics().logicalViewportWidth(), renderer.window().displayMetrics().logicalViewportHeight());
      return;
    }
    if (!aboutDialog.isOpen() && menuBar->openMenuIndex() < 0 && focus.handleEvent(renderer, ev)) {
      setFocusedEdit(dynamic_cast<LineEdit*>(focus.current()));
      return;
    }
    if (ev.type == render::InputEventType::TextInput && focusedEdit && menuBar->openMenuIndex() < 0 && !aboutDialog.isOpen()) {
      focusedEdit->setText(std::string(focusedEdit->text()) + ev.text);
      if (focusedEdit == nameEdit) {
        updateStatus();
      } else {
        const ShapedRun r = shaper.shape(focusedEdit->text(), theme.metrics.fontSize);
        consoleLog->setText(trFormat("Shaped: dir={} script={} glyphs={}", textDirectionName(r.direction), textScriptName(r.script), r.glyphs.size()));
      }
      return;
    }
    if (ev.type == render::InputEventType::KeyBackspace && focusedEdit) {
      std::string cur(focusedEdit->text());
      if (!cur.empty()) {
        popBackUtf8(cur);
        focusedEdit->setText(std::move(cur));
        if (focusedEdit == nameEdit) {
          updateStatus();
        }
      }
      return;
    }
    if (ev.type == render::InputEventType::MouseWheel) {
      if (!aboutDialog.isOpen() && centralTabs->currentIndex() == 0) {
        controlsViewport->handleWheel(ev.y, lastMousePos);
        updateHoverStates(lastMousePos);
      } else if (!aboutDialog.isOpen() && centralTabs->currentIndex() == 1) {
        (void)scrollArea->handleWheel(ev.y, lastMousePos);
      }
      return;
    }
    if (ev.type == render::InputEventType::MouseUp) {
      draggingSlider = false;

      clearAllPressed();
      return;
    }
    if (ev.type == render::InputEventType::MouseMove) {
      lastMousePos = {ev.x, ev.y};
      if (dataSplitter->isDragging()) {
        (void)dataSplitter->handleMouseMove(lastMousePos);
        return;
      }
      updateHoverStates(lastMousePos);
      return;
    }
    if (ev.type == render::InputEventType::MouseDown && ev.button == 1) {
      const Vec2 p{ev.x, ev.y};
      lastMousePos = p;
      if (menuBar->handleClick(p)) {
        return;
      }
      if (!toolBar->isFloating() && toolBar->handleClick(p)) {
        return;
      }
      if (dockManager.isDockActive(&hierarchyDock) && !hierarchyDock.isFloating() && hierarchyTree->handleClick(p)) {
        return;
      }
      if (dockManager.isDockActive(&inspectorDock) && !dockManager.hasNativeFloatingWindow(&inspectorDock) && inspDockBtn->geometry().contains(p)) {
        inspDockBtn->setPressed(true);
        inspDockBtn->click();
        return;
      }
      if (const int clickedTab = centralTabs->tabAt(p); clickedTab >= 0) {
        centralTabs->setCurrentIndex(clickedTab);
        setFocusedEdit(nullptr);
        return;
      }

      setFocusedEdit(nullptr);
      const int tab = centralTabs->currentIndex();
      if (tab == 0 && controlsViewport->geometry().contains(p)) {
        if (nameEdit->geometry().contains(p)) {
          setFocusedEdit(nameEdit);
        } else if (farsiEdit->geometry().contains(p)) {
          setFocusedEdit(farsiEdit);
        } else if (jpEdit->geometry().contains(p)) {
          setFocusedEdit(jpEdit);
        } else if (sinhalaEdit->geometry().contains(p)) {
          setFocusedEdit(sinhalaEdit);
        } else if (activeCheck->geometry().contains(p)) {
          activeCheck->setPressed(true);
          activeCheck->setChecked(!activeCheck->isChecked());
        } else if (util::rectContainsPoint(scaleSlider->hitRect(), p)) {
          draggingSlider = true;
          scaleSlider->setPressed(true);
          scaleSlider->setValueFromPosition(p.x);
        } else if (modeCombo->geometry().contains(p)) {
          modeCombo->showPopup(renderer);
        } else if (countSpin->geometry().contains(p)) {
          countSpin->setPressed(true);
          (void)countSpin->handleClick(p);
        } else if (massSpin->geometry().contains(p)) {
          massSpin->setPressed(true);
          (void)massSpin->handleClick(p);
        } else if (applyBtn->geometry().contains(p)) {
          applyBtn->setPressed(true);
          applyBtn->click();
        } else if (resetBtn->geometry().contains(p)) {
          resetBtn->setPressed(true);
          resetBtn->click();
        } else if (themeBtn->geometry().contains(p)) {
          themeBtn->setPressed(true);
          themeBtn->click();
        } else if (shadowBtn->geometry().contains(p)) {
          shadowBtn->setPressed(true);
          shadowBtn->click();
        } else if (dialogBtn->geometry().contains(p)) {
          dialogBtn->setPressed(true);
          dialogBtn->click();
        }
      } else if (tab == 1) {
        if (dataSplitter->handleMouseDown(p)) {
          return;
        }
        if (tableView->handleClick(p)) {
          return;
        }
        if (scrollArea->geometry().contains(p)) {
          for (auto* cb : layerCheckBoxes) {
            if (cb->geometry().contains(p)) {
              cb->setPressed(true);
              cb->setChecked(!cb->isChecked());
              return;
            }
          }
        }
      } else if (tab == 3) {
        for (auto* radio : {stereo, mono}) {
          if (radio->geometry().contains(p)) {
            radio->click();
          }
        }
        for (auto* slider : std::array<AbstractSlider*, 2>{volume, level}) {
          if (slider->geometry().contains(p)) {
            draggingControl = slider;
            slider->setPressed(true);
            slider->setValueFromPoint(p);
          }
        }
      } else if (tab == 2) {
        if (switchThemeBtn->geometry().contains(p)) {
          switchThemeBtn->setPressed(true);
          switchThemeBtn->click();
        } else if (toggleShadowBtn->geometry().contains(p)) {
          toggleShadowBtn->setPressed(true);
          toggleShadowBtn->click();
        } else if (floatDockBtn->geometry().contains(p)) {
          floatDockBtn->setPressed(true);
          floatDockBtn->click();
        }
      }
    }
  };

  auto renderFrame = [&]() {
    renderer.beginFrame(theme);
    menuBar->render(renderer, theme);
    toolBar->render(renderer, theme);
    dockManager.render(renderer, theme);
    statusBar->render(renderer, theme);
    if (aboutDialog.isOpen()) {
      aboutDialog.render(renderer, theme);
    }
    if (draggingSlider) {
      const float ratio = scaleSlider->value() / renderer.window().userScale();
      auto font = FontManager::current().defaultFont();
      font.pointSize *= ratio;
      const auto text = std::to_string(static_cast<int>(util::round(scaleSlider->value() * 100.f))) + "%";
      const auto size = renderer.measureText(text, font);
      const auto slider = scaleSlider->geometry();
      const float width = size.width + 22.f * ratio;
      const float height = size.height + 10.f * ratio;
      const auto center = util::rectCenter(scaleSlider->knobRect());
      const Rect box{util::clamp(center.x - width * .5f, 0.f, util::max(0.f, rootShell.geometry().width - width)), slider.y > height + 8 ? slider.y - height - 6 : slider.bottom() + 6, width, height};
      renderer.drawDropShadow(box, 4.f * ratio);
      renderer.drawRect(box, theme.palette.surface, theme.palette.accent, 4.f * ratio, ratio);
      renderer.drawText(util::centerTextInRect(box, size), text, theme.palette.textPrimary, font);
    }
    toolBar->renderPreview(renderer, theme);
    menuBar->renderOpenPopup(renderer, theme);
    if (!modeCombo->popupWindow()) {
      modeCombo->renderPopup(renderer, theme);
    }
    renderer.endFrame(screenshot.empty());
    if (!screenshot.empty()) {
      std::vector<std::uint8_t> pixels;
      std::uint32_t width;
      std::uint32_t height;
      if (!renderer.window().readPixelsRGBA8(pixels, width, height) || pixels.size() != std::size_t(width) * height * 4) {
        throw std::runtime_error("Cannot read the gallery framebuffer");
      }
      std::ofstream image(screenshot, std::ios::binary);
      image.exceptions(std::ios::failbit | std::ios::badbit);
      image << "P6\n" << width << " " << height << "\n255\n";
      for (std::size_t i = 0; i < pixels.size(); i += 4) {
        image.write(reinterpret_cast<const char*>(pixels.data() + i), 3);
      }
      image.close();
      renderer.window().present();
      return;
    }
    dockManager.renderFloatingWindows(renderer, theme);
    toolBar->renderFloating(renderer, theme);
    if (modeCombo->popupWindow()) {
      modeCombo->renderPopup(renderer, theme);
    }
  };

  while (renderer.window().isNativeWindow() && renderer.window().isOpen()) {
    render::InputEvent ev{};
    while (renderer.window().pollEvent(ev)) {
      if (ev.type == render::InputEventType::Quit) {
        renderer.window().close();
        break;
      }
      handleInput(ev);
    }
    if (!renderer.window().isOpen())
      break;
    modeCombo->pollPopupEvents();
    if (!aboutDialog.isOpen()) {
      toolBar->pollFloatingEvents();
    }
    dockManager.pollFloatingWindowEvents([&](dock::DockWidget* dock, const render::InputEvent& secEv) {
      if (dock == &hierarchyDock) {
        if (secEv.type == render::InputEventType::MouseMove) {
          hierarchyTree->handleMouseMove({secEv.x, secEv.y});
        }
        if (secEv.type == render::InputEventType::MouseDown && secEv.button == 1) {
          hierarchyTree->handleClick({secEv.x, secEv.y});
        }
      }
      if (dock != &inspectorDock) {
        return;
      }
      if (secEv.type == render::InputEventType::MouseMove) {
        inspDockBtn->setHovered(util::rectContainsPoint(inspDockBtn->geometry(), {secEv.x, secEv.y}));
      } else if (secEv.type == render::InputEventType::MouseDown && secEv.button == 1) {
        if (util::rectContainsPoint(inspDockBtn->geometry(), {secEv.x, secEv.y})) {
          inspDockBtn->setPressed(true);
          inspDockBtn->click();
        }
      } else if (secEv.type == render::InputEventType::MouseUp) {
        inspDockBtn->setPressed(false);
      }
    });
    layoutShell(renderer.window().displayMetrics().logicalViewportWidth(), renderer.window().displayMetrics().logicalViewportHeight());
    renderFrame();
    if (!screenshot.empty())
      return 0;
  }
  dockManager.saveLayout(settingsManager.settings());
  (void)settingsManager.save();
  return 0;
} catch (const std::exception& error) {
  std::cerr << error.what() << '\n';
  return 1;
}
