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
// Uses the selected render backend without requiring platform headers.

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

int main(int argc, char** argv) {

  glacier::CommandLineParser cli("glacier_demo [options]");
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

  glacier::Application app("GlacierUI Gallery", "GlacierUI", "0.5.0");
  glacier::SettingsManager settingsManager("demo.json");
  settingsManager.load();

  glacier::render::RendererConfig config{};
  config.windowTitle = glacier::tr("GlacierUI — Standard Widget Gallery");
  config.initialWidth = 1280;
  config.initialHeight = 760;

  std::string screenshot;
#if defined(_WIN32) && !GLACIER_WITH_SDL3
  config.backend = render::BackendType::Direct3D11;
#endif
  screenshot = cli.value("--screenshot");
  if (cli.has("--gl")) {
    config.backend = glacier::render::BackendType::OpenGL;
  }

  if (cli.has("--vulkan")) {
    config.backend = glacier::render::BackendType::Vulkan;
  }

  if (cli.has("--dx11")) {
    config.backend = glacier::render::BackendType::Direct3D11;
  }

  if (cli.has("--dx12")) {
    config.backend = glacier::render::BackendType::Direct3D12;
  }

  if (cli.has("--glfw")) {
    config.provider = glacier::render::WindowProvider::GLFW;
  }

  glacier::render::Renderer renderer(config);
  if (!renderer.isValid()) {
    return 1;
  }

  bool systemColors = settingsManager.value("theme") == "system";
  bool darkMode = settingsManager.value("theme", "dark") != "light";
  bool animations = settingsManager.value("animations", "1") != "0";
  bool dropShadows = settingsManager.value("drop_shadows", "1") != "0";

  auto buildTheme = [&]() {
    glacier::Theme t = systemColors ? glacier::Theme::system() : darkMode ? glacier::Theme::glacier() : glacier::Theme::light();
    t.metrics.enableDropShadows = dropShadows;
    if (!animations) {
      t.metrics.transitionMs = 0.f;
    }

    return t;
  };

  glacier::Theme theme = buildTheme();

  // --- Root Chrome: MenuBar, ToolBar, StatusBar ---
  glacier::Window rootShell("GlacierUI Standard Widget Gallery", {0.0f, 0.0f, 1280.0f, 760.0f});
  rootShell.setTitle(glacier::tr("GlacierUI Standard Widget Gallery"));
  auto* menuBar = rootShell.emplaceChild<glacier::MenuBar>();
  auto* fileMenu = menuBar->addMenu("&File");
  fileMenu->setTitle(glacier::tr("&File"));
  auto* viewMenu = menuBar->addMenu("&View");
  viewMenu->setTitle(glacier::tr("&View"));
  auto* toolsMenu = menuBar->addMenu("&Tools");
  toolsMenu->setTitle(glacier::tr("&Tools"));
  auto* helpMenu = menuBar->addMenu("&Help");
  helpMenu->setTitle(glacier::tr("&Help"));

  auto* applyAction = rootShell.emplaceChild<glacier::Action>("&Apply");
  applyAction->setText(glacier::tr("&Apply"));
  auto* resetAction = rootShell.emplaceChild<glacier::Action>("&Reset");
  resetAction->setText(glacier::tr("&Reset"));
  auto* systemAction = rootShell.emplaceChild<glacier::Action>("Use &System Colors");
  systemAction->setText(glacier::tr("Use &System Colors"));
  auto* darkAction = rootShell.emplaceChild<glacier::Action>("Glacier");
  darkAction->setText(glacier::tr("Glacier"));
  auto* lightAction = rootShell.emplaceChild<glacier::Action>("Snowfield");
  lightAction->setText(glacier::tr("Snowfield"));
  glacier::ActionGroup palettes;
  for (auto* action : {darkAction, lightAction, systemAction}) {
    palettes.addAction(action);
  }

  (systemColors ? systemAction : darkMode ? darkAction : lightAction)->setChecked(true);
  darkAction->setDecoration(glacier::tr("Dark"));
  lightAction->setDecoration(glacier::tr("Light"));
  auto* themeAction = rootShell.emplaceChild<glacier::Action>("Toggle &Theme");
  themeAction->setText(glacier::tr("Toggle &Theme"));
  auto* shadowAction = rootShell.emplaceChild<glacier::Action>("Drop &Shadows");
  shadowAction->setText(glacier::tr("Drop &Shadows"));
  shadowAction->setCheckable(true);
  shadowAction->setChecked(dropShadows);
  auto* floatAction = rootShell.emplaceChild<glacier::Action>("&Float Dock");
  floatAction->setText(glacier::tr("&Float Dock"));
  auto* aboutAction = rootShell.emplaceChild<glacier::Action>("&About");
  aboutAction->setText(glacier::tr("&About"));

  const auto galleryIcon = [](const std::string& name) {
    const auto base = "assets/icons/" + name;
    const auto icon = glacier::Image::loadSVG(base + ".svg");
    return icon.isNull() ? glacier::Image::loadPNG(base + ".png") : icon;
  };

  applyAction->setIcon(galleryIcon("apply"));
  resetAction->setIcon(galleryIcon("reset"));
  floatAction->setIcon(galleryIcon("detach"));
  const auto appIcon = galleryIcon("glacier");
  renderer.window().setIcon(appIcon);
  aboutAction->setIcon(appIcon);
  fileMenu->addAction(applyAction);
  fileMenu->addAction(resetAction);
  viewMenu->addAction(darkAction);
  viewMenu->addAction(lightAction);
  viewMenu->addAction(systemAction);
  viewMenu->addAction(shadowAction);
  auto* animateAction = rootShell.emplaceChild<glacier::Action>("UI Animations");
  animateAction->setText(glacier::tr("UI Animations"));
  animateAction->setCheckable(true);
  animateAction->setChecked(animations);
  viewMenu->addAction(animateAction);
  auto animationConnection = animateAction->triggered.connectScoped([&](bool enabled) {
    animations = enabled;
    theme = buildTheme();
    settingsManager.setValue("animations", enabled);
    (void)settingsManager.save();
  });

  systemAction->setDecoration(aboutAction->icon());
  toolsMenu->addAction(floatAction);
  helpMenu->addAction(aboutAction);

  auto* toolBar = rootShell.emplaceChild<glacier::ToolBar>();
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

  auto* statusBar = rootShell.emplaceChild<glacier::StatusBar>();
  statusBar->showMessage(glacier::tr("Ready"));
  statusBar->setSections({std::string(renderer.device().deviceName()), "Noto Sans", "HarfBuzz"});

  // --- Multi-Window & Multi-Zone Docking Manager ---
  glacier::dock::WindowManager windowManager(renderer.device());
  glacier::dock::DockManager dockManager(&windowManager);
  auto* borderAction = rootShell.emplaceChild<glacier::Action>("System Dock Borders");
  borderAction->setText(glacier::tr("System Dock Borders"));
  borderAction->setCheckable(true);
  borderAction->setChecked(settingsManager.value("dock_borders", "1") != "0");
  dockManager.setFloatingWindowBorders(borderAction->isChecked());
  viewMenu->addAction(borderAction);
  auto borderConnection = borderAction->triggered.connectScoped([&](bool enabled) {
    dockManager.setFloatingWindowBorders(enabled);
    settingsManager.setValue("dock_borders", enabled);
    (void)settingsManager.save();
  });

  // Left Dock: Hierarchy TreeView
  glacier::dock::DockWidget hierarchyDock("Hierarchy");
  hierarchyDock.setTitle(glacier::tr("Hierarchy"));
  auto* hierarchyTree = hierarchyDock.emplaceChild<glacier::TreeView>();
  auto& sceneRoot = hierarchyTree->addRootItem(glacier::tr("Scene"));
  sceneRoot.children.push_back(glacier::TreeNode{"GlacierHero", true, {}});
  sceneRoot.children.back().icon = aboutAction->icon();
  sceneRoot.children.push_back(glacier::TreeNode{"MainCamera", true, {}});
  sceneRoot.children.push_back(glacier::TreeNode{"SunLight", true, {}});
  sceneRoot.children.push_back(glacier::TreeNode{"SnowParticles", true, {}});
  hierarchyTree->setSelectedRow(1);
  hierarchyDock.setContentWidget(hierarchyTree);

  // Right Dock: Inspector (detachable into floating secondary OS window)
  glacier::dock::DockWidget inspectorDock("Inspector");
  inspectorDock.setTitle(glacier::tr("Inspector"));
  auto* inspectorBox = inspectorDock.emplaceChild<glacier::Widget>();
  auto* inspectorLayout = inspectorBox->setLayout<glacier::VBoxLayout>();
  inspectorLayout->setMargins(glacier::Margins::uniform(8.0f));
  inspectorLayout->setSpacing(6.0f);
  auto* inspDevice = inspectorBox->emplaceChild<glacier::Label>(glacier::trFormat("Device: {}", renderer.device().deviceName()));
  auto* inspFont = inspectorBox->emplaceChild<glacier::Label>(glacier::tr("Font: Noto Sans"));
  auto* inspDockBtn = inspectorBox->emplaceChild<glacier::PushButton>(glacier::tr("Detach / Redock"));
  inspectorLayout->addWidget(inspDevice);
  inspectorLayout->addWidget(inspFont);
  inspectorLayout->addWidget(inspDockBtn);
  inspectorLayout->addStretch(1);
  inspectorDock.setContentWidget(inspectorBox);

  // Bottom Dock: Console Log
  glacier::dock::DockWidget consoleDock("Console");
  consoleDock.setTitle(glacier::tr("Console"));
  auto* consoleLog = consoleDock.emplaceChild<glacier::Label>(glacier::tr("Ready"));
  consoleDock.setContentWidget(consoleLog);

  // --- Central Area: Standard TabWidget Gallery ---
  auto* centralTabs = rootShell.emplaceChild<glacier::TabWidget>();

  // Tab 1: Controls
  auto* controlsViewport = centralTabs->emplaceChild<glacier::ScrollArea>();
  auto* controlsPage = controlsViewport->emplaceChild<glacier::Widget>();
  auto* controlsLayout = controlsPage->setLayout<glacier::VBoxLayout>();
  controlsLayout->setMargins(glacier::Margins::uniform(12.0f));
  controlsLayout->setSpacing(10.0f);

  auto* formGroup = controlsPage->emplaceChild<glacier::GroupBox>(glacier::tr("Entity Inspector"));
  auto* formGrid = formGroup->setLayout<glacier::GridLayout>();
  formGrid->setMargins(glacier::Margins::uniform(12.0f));
  formGrid->setSpacing(8.0f);

  auto* nameLbl = formGroup->emplaceChild<glacier::Label>(glacier::tr("Name:"));
  auto* nameEdit = formGroup->emplaceChild<glacier::LineEdit>("GlacierHero");
  nameEdit->setPlaceholderText(glacier::tr("Enter entity name..."));

  auto* activeLbl = formGroup->emplaceChild<glacier::Label>(glacier::tr("State:"));
  auto* activeCheck = formGroup->emplaceChild<glacier::CheckBox>(glacier::tr("Active & Visible"));
  activeCheck->setChecked(true);

  auto* scaleLbl = formGroup->emplaceChild<glacier::Label>(glacier::tr("Scale:"));
  auto* scaleSlider = formGroup->emplaceChild<glacier::Slider>(.75f, 2.5f, renderer.window().userScale());

  scaleSlider->setSingleStep(.05f);
  auto* modeLbl = formGroup->emplaceChild<glacier::Label>(glacier::tr("Physics:"));
  auto* modeCombo = formGroup->emplaceChild<glacier::ComboBox>();
  modeCombo->addItem(glacier::tr("Static"));
  modeCombo->addItem(glacier::tr("Dynamic"));
  modeCombo->addItem(glacier::tr("Kinematic"));
  modeCombo->setCurrentIndex(1);

  auto* countLbl = formGroup->emplaceChild<glacier::Label>(glacier::tr("Instances:"));
  auto* countSpin = formGroup->emplaceChild<glacier::SpinBox>(1, 100, 4);

  auto* massLbl = formGroup->emplaceChild<glacier::Label>(glacier::tr("Mass (kg):"));
  auto* massSpin = formGroup->emplaceChild<glacier::DoubleSpinBox>(0.1, 500.0, 12.5);
  massSpin->setSingleStep(0.5);

  auto* loadLbl = formGroup->emplaceChild<glacier::Label>(glacier::tr("Build Progress:"));
  auto* loadBar = formGroup->emplaceChild<glacier::ProgressBar>(0.0f, 100.0f, 68.0f);

  auto* farsiLbl = formGroup->emplaceChild<glacier::Label>(glacier::tr("Farsi (RTL):"));
  auto* farsiEdit = formGroup->emplaceChild<glacier::LineEdit>("سلام گلیشیر");
  farsiEdit->setPlaceholderText(glacier::tr("Farsi / Persian RTL text..."));

  auto* jpLbl = formGroup->emplaceChild<glacier::Label>(glacier::tr("Japanese:"));
  auto* jpEdit = formGroup->emplaceChild<glacier::LineEdit>("こんにちは氷河UI");
  jpEdit->setPlaceholderText(glacier::tr("Japanese text..."));
  auto* sinhalaLabel = formGroup->emplaceChild<glacier::Label>(glacier::tr("Sinhala:"));
  auto* sinhalaEdit = formGroup->emplaceChild<glacier::LineEdit>("ආයුබෝවන්! ශ්‍රී ලංකාව • සිංහල භාෂාව");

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

  glacier::TextShaper shaper;
  const glacier::ShapedRun faRun = shaper.shape(farsiEdit->text(), theme.metrics.fontSize);
  const glacier::ShapedRun jpRun = shaper.shape(jpEdit->text(), theme.metrics.fontSize);
  consoleLog->setText(glacier::trFormat("Ready | Farsi={}/{}g | JP={}/{}g | HB={}", glacier::textDirectionName(faRun.direction), faRun.glyphs.size(), glacier::textScriptName(jpRun.script),
                                        jpRun.glyphs.size(), glacier::TextShaper::isHarfBuzzAvailable() ? glacier::tr("ON") : glacier::tr("Fallback")));

  auto* buttonBar = controlsPage->emplaceChild<glacier::Widget>();
  auto* buttonRow = buttonBar->setLayout<glacier::HBoxLayout>();
  buttonRow->setMargins(glacier::Margins::uniform(0.0f));
  buttonRow->setSpacing(8.0f);

  auto* applyBtn = buttonBar->emplaceChild<glacier::PushButton>(glacier::tr("Apply"));
  auto* resetBtn = buttonBar->emplaceChild<glacier::PushButton>(glacier::tr("Reset"));
  auto* themeBtn = buttonBar->emplaceChild<glacier::PushButton>(glacier::tr("Toggle Theme"));
  auto* shadowBtn = buttonBar->emplaceChild<glacier::PushButton>(glacier::tr("Drop Shadows"));
  auto* dialogBtn = buttonBar->emplaceChild<glacier::PushButton>(glacier::tr("About"));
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
  auto* dataPage = centralTabs->emplaceChild<glacier::Widget>();
  auto* dataLayout = dataPage->setLayout<glacier::VBoxLayout>();
  dataLayout->setMargins(glacier::Margins::uniform(10.0f));
  dataLayout->setSpacing(8.0f);

  auto* dataSplitter = dataPage->emplaceChild<glacier::Splitter>(glacier::Orientation::Horizontal);
  auto* tableView = dataSplitter->emplaceChild<glacier::TableView>();
  tableView->setHeaders({glacier::tr("Property"), glacier::tr("Value")});
  tableView->addRow({glacier::tr("Framework"), "GlacierUI"});
  tableView->addRow({glacier::tr("Renderer"), std::string(renderer.device().backendName())});
  tableView->addRow({glacier::tr("Flagship Font"), "Noto Sans"});
  tableView->addRow({glacier::tr("Corners"), glacier::tr("Rounded (4px)")});
  tableView->addRow({glacier::tr("Borders"), glacier::tr("Thin Gradient (1px)")});
  tableView->setSelectedRow(0);

  auto* scrollArea = dataSplitter->emplaceChild<glacier::ScrollArea>();
  auto* scrollContent = scrollArea->emplaceChild<glacier::Widget>();
  auto* scrollLayout = scrollContent->setLayout<glacier::VBoxLayout>();
  scrollLayout->setMargins(glacier::Margins::uniform(8.0f));
  scrollLayout->setSpacing(6.0f);
  std::vector<glacier::CheckBox*> layerCheckBoxes;
  layerCheckBoxes.reserve(8);
  for (int i = 1; i <= 8; ++i) {
    auto* layerCb = scrollContent->emplaceChild<glacier::CheckBox>(glacier::trFormat("Render Layer {}", i));
    layerCb->setChecked(i % 2 == 1);
    scrollLayout->addWidget(layerCb);
    layerCheckBoxes.push_back(layerCb);
  }

  scrollArea->setContentWidget(scrollContent);
  dataSplitter->setWidgets(tableView, scrollArea);
  dataSplitter->setRatio(0.55f);
  dataLayout->addWidget(dataSplitter, 1);

  // Tab 3: Theme & Multi-Window Docks
  auto* themePage = centralTabs->emplaceChild<glacier::Widget>();
  auto* themeLayout = themePage->setLayout<glacier::VBoxLayout>();
  themeLayout->setMargins(glacier::Margins::uniform(12.0f));
  themeLayout->setSpacing(8.0f);
  auto* themeInfo = themePage->emplaceChild<glacier::Label>(systemColors ? glacier::tr("Active Theme: System colors")
                                                            : darkMode   ? glacier::tr("Active Theme: Glacier Dark (Arctic Slate & Ice Cyan)")
                                                                         : glacier::tr("Active Theme: Snowfield Light (Frosted Slate & Cerulean)"));
  auto* shadowInfo = themePage->emplaceChild<glacier::Label>(dropShadows ? glacier::tr("Drop Shadows: Enabled") : glacier::tr("Drop Shadows: Disabled"));
  auto* switchThemeBtn = themePage->emplaceChild<glacier::PushButton>(glacier::tr("Switch Theme"));
  auto* toggleShadowBtn = themePage->emplaceChild<glacier::PushButton>(glacier::tr("Toggle Drop Shadows"));
  auto* floatDockBtn = themePage->emplaceChild<glacier::PushButton>(glacier::tr("Float / Redock Inspector"));
  themeLayout->addWidget(themeInfo);
  themeLayout->addWidget(shadowInfo);
  themeLayout->addWidget(switchThemeBtn, 0, glacier::Alignment::Leading);
  themeLayout->addWidget(toggleShadowBtn, 0, glacier::Alignment::Leading);
  themeLayout->addWidget(floatDockBtn, 0, glacier::Alignment::Leading);
  themeLayout->addStretch(1);

  auto* audioPage = centralTabs->emplaceChild<glacier::Widget>();
  auto* audioLayout = audioPage->setLayout<glacier::VBoxLayout>();
  audioLayout->setMargins(glacier::Margins::uniform(18));
  audioLayout->setSpacing(10);
  auto* stereo = audioPage->emplaceChild<glacier::RadioButton>(glacier::tr("Stereo"));
  auto* mono = audioPage->emplaceChild<glacier::RadioButton>(glacier::tr("Mono"));
  stereo->setChecked(true);
  auto* volume = audioPage->emplaceChild<glacier::Dial>();
  auto* level = audioPage->emplaceChild<glacier::ScrollBar>(glacier::Orientation::Horizontal);
  auto* volumeLabel = audioPage->emplaceChild<glacier::Label>(glacier::tr("Volume"));
  auto volumeChanged = volume->valueChanged.connectScoped([&](float value) {
    level->setValue(value);
    volumeLabel->setText(glacier::trFormat("Volume   {}%", int(std::round(value))));
  });

  auto levelChanged = level->valueChanged.connectScoped([&](float value) {
    volume->setValue(value);
  });

  volume->setValue(65);
  audioLayout->addWidget(audioPage->emplaceChild<glacier::Label>(glacier::tr("Output channels")));
  audioLayout->addWidget(stereo, 0, glacier::Alignment::Leading);
  audioLayout->addWidget(mono, 0, glacier::Alignment::Leading);
  audioLayout->addWidget(volume, 0, glacier::Alignment::Center);
  audioLayout->addWidget(volumeLabel, 0, glacier::Alignment::Center);
  audioLayout->addWidget(level);
  audioLayout->addStretch(1);

  controlsViewport->setContentWidget(controlsPage);
  centralTabs->addTab(controlsViewport, glacier::tr("Controls"));
  centralTabs->addTab(dataPage, glacier::tr("Data & Views"));
  centralTabs->addTab(themePage, glacier::tr("Theme & Docks"));

  centralTabs->addTab(audioPage, glacier::tr("Audio"));
  dockManager.setCentralWidget(centralTabs);
  dockManager.addDockWidget(&hierarchyDock, glacier::dock::DockArea::Left);
  dockManager.addDockWidget(&inspectorDock, glacier::dock::DockArea::Right);
  dockManager.addDockWidget(&consoleDock, glacier::dock::DockArea::Bottom);

  // About Dialog overlay
  glacier::Dialog aboutDialog("About GlacierUI", {420.0f, 240.0f, 440.0f, 200.0f});
  aboutDialog.setTitle(glacier::tr("About GlacierUI"));
  aboutDialog.setOpen(false);
  glacier::DialogButtonBox aboutButtons;
  auto* dlgText = aboutDialog.emplaceChild<glacier::Label>(glacier::tr("GlacierUI — C++23 Qt-Style UI Framework"));
  auto* dlgClose = aboutDialog.emplaceChild<glacier::PushButton>(glacier::tr("Close"));

  dockManager.restoreLayout(settingsManager.settings());

  // Layout helper for root chrome + docked workspace
  auto layoutShell = [&](float winW, float winH) {
    rootShell.setGeometry({0.0f, 0.0f, winW, winH});
    menuBar->setGeometry({0.0f, 0.0f, winW, 26.0f});

    statusBar->setGeometry({0.0f, glacier::util::max(0.0f, winH - 24.0f), winW, 24.0f});
    const float toolTop = menuBar->geometry().bottom() + theme.metrics.framePaddingY;
    const glacier::Rect workspace{0, toolTop, winW, glacier::util::max(0.f, statusBar->geometry().y - toolTop)};
    dockManager.layout(glacier::util::rectInset(toolBar->layoutIn(workspace), glacier::Margins::uniform(theme.metrics.framePaddingY)));
    aboutDialog.layoutIn({0, 0, winW, winH}, {440, 200});
    auto dg = aboutDialog.contentsRect();
    dlgText->setGeometry({dg.x + 16, dg.y + 16, dg.width - 32, 32});
    aboutButtons.layout({dg.x + 16, dg.bottom() - 54, dg.width - 32, 40}, {nullptr, dlgClose, nullptr});
  };

  layoutShell(static_cast<float>(config.initialWidth), static_cast<float>(config.initialHeight));

  // --- Wire Signals ---
  auto updateStatus = [&]() {
    const auto status = glacier::trFormat("Entity={} | Active={} | Scale={:.2f} | Mode={} | N={} | Shadows={}", nameEdit->text(), activeCheck->isChecked() ? glacier::tr("Yes") : glacier::tr("No"),
                                          scaleSlider->value(), modeCombo->currentText(), countSpin->value(), dropShadows ? glacier::tr("On") : glacier::tr("Off"));
    statusBar->showMessage(status);
    consoleLog->setText(status);
  };

  auto changeTheme = [&](bool system) {
    systemColors = system;
    (system ? systemAction : darkMode ? darkAction : lightAction)->setChecked(true);
    theme = buildTheme();
    themeInfo->setText(systemColors ? glacier::tr("Active Theme: System colors")
                       : darkMode   ? glacier::tr("Active Theme: Glacier Dark (Arctic Slate & Ice Cyan)")
                                    : glacier::tr("Active Theme: Snowfield Light (Frosted Slate & Cerulean)"));
    settingsManager.setValue("theme", systemColors ? "system" : darkMode ? "dark" : "light");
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
    shadowInfo->setText(dropShadows ? glacier::tr("Drop Shadows: Enabled") : glacier::tr("Drop Shadows: Disabled"));
    settingsManager.setValue("drop_shadows", dropShadows);
    (void)settingsManager.save();
    updateStatus();
  };

  auto toggleFloatInspector = [&]() {
    if (inspectorDock.isFloating()) {
      dockManager.redockWidget(&inspectorDock, glacier::dock::DockArea::Right);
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
  auto c7 = dialogBtn->clicked.connectScoped([&]() {
    aboutDialog.setOpen(true);
  });

  auto c8 = dlgClose->clicked.connectScoped([&]() {
    aboutDialog.accept();
  });

  auto c9 = floatDockBtn->clicked.connectScoped(toggleFloatInspector);
  auto c10 = inspDockBtn->clicked.connectScoped(toggleFloatInspector);
  auto c11 = activeCheck->toggled.connectScoped([&](bool) {
    updateStatus();
  });

  auto c12 = scaleSlider->valueChanged.connectScoped([&](float v) {
    loadBar->setValue(v * 25.0f);
    if (!scaleSlider->isPressed()) {
      renderer.window().setUserScale(v);
    }

    updateStatus();
  });

  auto c13 = modeCombo->currentIndexChanged.connectScoped([&](int) {
    updateStatus();
  });

  auto c14 = hierarchyTree->selectionChanged.connectScoped([&](int row) {
    const std::string_view label = hierarchyTree->rowLabel(row);
    if (!label.empty()) {
      nameEdit->setText(std::string(label));
      updateStatus();
    }
  });

  auto c15 = tableView->rowSelected.connectScoped([&](int row) {
    const auto msg = glacier::trFormat("DataView row {}: {} = {}", row, tableView->cellText(row, 0), tableView->cellText(row, 1));
    statusBar->showMessage(msg);
    consoleLog->setText(msg);
  });

  auto c16 = countSpin->valueChanged.connectScoped([&](int) {
    updateStatus();
  });

  auto c17 = massSpin->valueChanged.connectScoped([&](double) {
    updateStatus();
  });

  std::vector<glacier::ScopedConnection> layerConnections;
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
  auto a1 = applyAction->triggered.connectScoped([&](bool) {
    updateStatus();
  });

  auto a2 = resetAction->triggered.connectScoped([&](bool) {
    resetBtn->click();
  });

  auto a3 = themeAction->triggered.connectScoped([&](bool) {
    toggleTheme();
  });

  auto a4 = shadowAction->triggered.connectScoped([&](bool) {
    toggleShadows();
  });

  auto a5 = floatAction->triggered.connectScoped([&](bool) {
    toggleFloatInspector();
  });

  auto a6 = aboutAction->triggered.connectScoped([&](bool) {
    aboutDialog.setOpen(true);
  });

  glacier::LineEdit* focusedEdit = nullptr;
  auto setFocusedEdit = [&](glacier::LineEdit* next) {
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

  auto updateHoverStates = [&](const glacier::Vec2& mp) {
    const bool modalOpen = aboutDialog.isOpen();
    dlgClose->setHovered(modalOpen && glacier::util::rectContainsPoint(dlgClose->geometry(), mp));
    if (modalOpen) {
      return;
    }

    if (!toolBar->isFloating()) {
      (void)toolBar->handleMouseMove(mp);
    }

    if (dockManager.isDockActive(&hierarchyDock) && !hierarchyDock.isFloating()) {
      (void)hierarchyTree->handleMouseMove(mp);
    }

    if (dockManager.isDockActive(&inspectorDock) && !dockManager.hasNativeFloatingWindow(&inspectorDock)) {
      inspDockBtn->setHovered(glacier::util::rectContainsPoint(inspDockBtn->geometry(), mp));
    }

    const int tab = centralTabs->currentIndex();
    for (auto* control : std::array<glacier::Widget*, 4>{stereo, mono, volume, level}) {
      control->setHovered(tab == 3 && control->geometry().contains(mp));
    }

    const bool onTab0 = tab == 0 && controlsViewport->geometry().contains(mp);
    nameEdit->setHovered(onTab0 && glacier::util::rectContainsPoint(nameEdit->geometry(), mp));
    activeCheck->setHovered(onTab0 && glacier::util::rectContainsPoint(activeCheck->geometry(), mp));
    scaleSlider->setHovered(onTab0 && glacier::util::rectContainsPoint(scaleSlider->hitRect(), mp));
    modeCombo->setHovered(onTab0 && glacier::util::rectContainsPoint(modeCombo->geometry(), mp));
    if (onTab0) {
      (void)countSpin->handleMouseMove(mp);
      (void)massSpin->handleMouseMove(mp);
    } else {
      countSpin->setHovered(false);
      massSpin->setHovered(false);
    }

    farsiEdit->setHovered(onTab0 && glacier::util::rectContainsPoint(farsiEdit->geometry(), mp));
    jpEdit->setHovered(onTab0 && glacier::util::rectContainsPoint(jpEdit->geometry(), mp));
    sinhalaEdit->setHovered(onTab0 && sinhalaEdit->geometry().contains(mp));
    applyBtn->setHovered(onTab0 && glacier::util::rectContainsPoint(applyBtn->geometry(), mp));
    resetBtn->setHovered(onTab0 && glacier::util::rectContainsPoint(resetBtn->geometry(), mp));
    themeBtn->setHovered(onTab0 && glacier::util::rectContainsPoint(themeBtn->geometry(), mp));
    shadowBtn->setHovered(onTab0 && glacier::util::rectContainsPoint(shadowBtn->geometry(), mp));
    dialogBtn->setHovered(onTab0 && glacier::util::rectContainsPoint(dialogBtn->geometry(), mp));

    const bool onTab1 = (tab == 1);
    if (onTab1) {
      (void)dataSplitter->handleMouseMove(mp);
      (void)tableView->handleMouseMove(mp);
      const bool inScroll = glacier::util::rectContainsPoint(scrollArea->geometry(), mp);
      for (auto* cb : layerCheckBoxes) {
        cb->setHovered(inScroll && glacier::util::rectContainsPoint(cb->geometry(), mp));
      }
    } else {
      tableView->clearHover();
      dataSplitter->setHovered(false);
      for (auto* cb : layerCheckBoxes) {
        cb->setHovered(false);
      }
    }

    const bool onTab2 = (tab == 2);
    switchThemeBtn->setHovered(onTab2 && glacier::util::rectContainsPoint(switchThemeBtn->geometry(), mp));
    toggleShadowBtn->setHovered(onTab2 && glacier::util::rectContainsPoint(toggleShadowBtn->geometry(), mp));
    floatDockBtn->setHovered(onTab2 && glacier::util::rectContainsPoint(floatDockBtn->geometry(), mp));
  };

  glacier::AbstractSlider* draggingControl = nullptr;
  glacier::FocusChain focus(*centralTabs);
  bool draggingSlider = false;
  glacier::Vec2 lastMousePos{};
  auto handleInput = [&](const glacier::render::InputEvent& ev) {
    if (aboutDialog.isOpen() && ev.type != glacier::render::InputEventType::Resize && ev.type != glacier::render::InputEventType::DpiChanged) {
      using enum glacier::render::InputEventType;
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
      using enum glacier::render::InputEventType;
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
      using enum glacier::render::InputEventType;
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

    if (!aboutDialog.isOpen() && menuBar->handleEvent(ev)) {
      return;
    }

    if (!aboutDialog.isOpen() && menuBar->openMenuIndex() < 0 && (toolBar->handleEvent(renderer, ev) || dockManager.handleEvent(ev))) {
      return;
    }

    if (ev.type == glacier::render::InputEventType::Resize || ev.type == glacier::render::InputEventType::DpiChanged) {
      layoutShell(renderer.window().displayMetrics().logicalViewportWidth(), renderer.window().displayMetrics().logicalViewportHeight());
      return;
    }

    if (!aboutDialog.isOpen() && menuBar->openMenuIndex() < 0 && focus.handleEvent(renderer, ev)) {
      setFocusedEdit(dynamic_cast<glacier::LineEdit*>(focus.current()));
      return;
    }

    if (ev.type == glacier::render::InputEventType::TextInput && focusedEdit && menuBar->openMenuIndex() < 0 && !aboutDialog.isOpen()) {
      focusedEdit->setText(std::string(focusedEdit->text()) + ev.text);
      if (focusedEdit == nameEdit) {
        updateStatus();
      } else {
        const glacier::ShapedRun r = shaper.shape(focusedEdit->text(), theme.metrics.fontSize);
        consoleLog->setText(glacier::trFormat("Shaped: dir={} script={} glyphs={}", glacier::textDirectionName(r.direction), glacier::textScriptName(r.script), r.glyphs.size()));
      }

      return;
    }

    if (ev.type == glacier::render::InputEventType::KeyBackspace && focusedEdit) {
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

    if (ev.type == glacier::render::InputEventType::MouseWheel) {
      if (!aboutDialog.isOpen() && centralTabs->currentIndex() == 0) {
        controlsViewport->handleWheel(ev.y, lastMousePos);
        updateHoverStates(lastMousePos);
      } else if (!aboutDialog.isOpen() && centralTabs->currentIndex() == 1) {
        (void)scrollArea->handleWheel(ev.y, lastMousePos);
      }

      return;
    }

    if (ev.type == glacier::render::InputEventType::MouseUp) {
      draggingSlider = false;

      clearAllPressed();
      return;
    }

    if (ev.type == glacier::render::InputEventType::MouseMove) {
      lastMousePos = {ev.x, ev.y};
      if (dataSplitter->isDragging()) {
        (void)dataSplitter->handleMouseMove(lastMousePos);
        return;
      }

      updateHoverStates(lastMousePos);
      return;
    }

    if (ev.type == glacier::render::InputEventType::MouseDown && ev.button == 1) {
      const glacier::Vec2 p{ev.x, ev.y};
      lastMousePos = p;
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
        } else if (glacier::util::rectContainsPoint(scaleSlider->hitRect(), p)) {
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

        for (auto* slider : std::array<glacier::AbstractSlider*, 2>{volume, level}) {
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
      auto font = glacier::FontManager::current().defaultFont();
      font.pointSize *= ratio;
      const auto text = std::to_string(static_cast<int>(glacier::util::round(scaleSlider->value() * 100.f))) + "%";
      const auto size = renderer.measureText(text, font);
      const auto slider = scaleSlider->geometry();
      const float width = size.width + 22.f * ratio;
      const float height = size.height + 10.f * ratio;
      const auto center = glacier::util::rectCenter(scaleSlider->knobRect());
      const glacier::Rect box{glacier::util::clamp(center.x - width * .5f, 0.f, glacier::util::max(0.f, rootShell.geometry().width - width)),
                              slider.y > height + 8 ? slider.y - height - 6 : slider.bottom() + 6, width, height};
      renderer.drawDropShadow(box, 4.f * ratio);
      renderer.drawRect(box, theme.palette.surface, theme.palette.accent, 4.f * ratio, ratio);
      renderer.drawText(glacier::util::centerTextInRect(box, size), text, theme.palette.textPrimary, font);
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
        std::cerr << "Cannot read the gallery framebuffer\n";
        return false;
      }

      std::ofstream image(screenshot, std::ios::binary);
      image << "P6\n" << width << " " << height << "\n255\n";
      for (std::size_t i = 0; i < pixels.size(); i += 4) {
        image.write(reinterpret_cast<const char*>(pixels.data() + i), 3);
      }

      image.close();
      if (!image) {
        std::cerr << "Cannot write screenshot to " << screenshot << '\n';
        return false;
      }

      renderer.window().present();
      return renderer.isValid();
    }

    dockManager.renderFloatingWindows(renderer, theme);
    toolBar->renderFloating(renderer, theme);
    if (modeCombo->popupWindow()) {
      modeCombo->renderPopup(renderer, theme);
    }

    return renderer.isValid();
  };

  while (renderer.window().isNativeWindow() && renderer.window().isOpen()) {
    glacier::render::InputEvent ev{};
    while (renderer.window().pollEvent(ev)) {
      if (ev.type == glacier::render::InputEventType::Quit) {
        renderer.window().close();
        break;
      }

      handleInput(ev);
    }

    if (!renderer.window().isOpen()) {
      break;
    }

    modeCombo->pollPopupEvents();
    if (!aboutDialog.isOpen()) {
      toolBar->pollFloatingEvents();
    }

    dockManager.pollFloatingWindowEvents([&](glacier::dock::DockWidget* dock, const glacier::render::InputEvent& secEv) {
      if (dock == &hierarchyDock) {
        if (secEv.type == glacier::render::InputEventType::MouseMove) {
          hierarchyTree->handleMouseMove({secEv.x, secEv.y});
        }

        if (secEv.type == glacier::render::InputEventType::MouseDown && secEv.button == 1) {
          hierarchyTree->handleClick({secEv.x, secEv.y});
        }
      }

      if (dock != &inspectorDock) {
        return;
      }

      if (secEv.type == glacier::render::InputEventType::MouseMove) {
        inspDockBtn->setHovered(glacier::util::rectContainsPoint(inspDockBtn->geometry(), {secEv.x, secEv.y}));
      } else if (secEv.type == glacier::render::InputEventType::MouseDown && secEv.button == 1) {
        if (glacier::util::rectContainsPoint(inspDockBtn->geometry(), {secEv.x, secEv.y})) {
          inspDockBtn->setPressed(true);
          inspDockBtn->click();
        }
      } else if (secEv.type == glacier::render::InputEventType::MouseUp) {
        inspDockBtn->setPressed(false);
      }
    });

    layoutShell(renderer.window().displayMetrics().logicalViewportWidth(), renderer.window().displayMetrics().logicalViewportHeight());
    if (!renderFrame()) {
      return 1;
    }

    if (!screenshot.empty()) {
      return 0;
    }
  }

  dockManager.saveLayout(settingsManager.settings());
  (void)settingsManager.save();
  return 0;
}
