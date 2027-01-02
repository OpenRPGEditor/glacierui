#include "glacier/Glacier.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/widgets/containers/ScrollViewport.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/dialogs/DialogButtonBox.hpp"
#include "TestSupport.hpp"

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <string>

int main() {
  useHeadlessDefaults();

  {
    glacier::ScrollViewport area;
    using enum glacier::render::InputEventType;
    area.layout({2, 3, 114, 114}, 110, 300);
    CHECK(area.view().width == 100 && area.view().height == 100);
    CHECK(area.handle({.type = MouseWheel, .y = -1}, {10, 10}));
    CHECK(area.offset().y == 48 && area.origin().y == -45);
    CHECK(area.handle({.type = MouseWheel, .y = -1, .shift = true}, {10, 10}));
    CHECK(area.offset().x == 10);
    CHECK(area.handle({.type = MouseDown, .x = 108, .y = 40, .button = 1}, {}));
    CHECK(area.dragging());
    CHECK(area.handle({.type = MouseMove, .x = 109, .y = 80, .leftButtonHeld = false}, {}));
    CHECK(!area.dragging());
    area.layout({2, 3, 500, 500}, 110, 300);
    CHECK(area.offset().x == 0 && area.offset().y == 0 && area.view().height == 500);
  }

  {
    glacier::CommandLineParser cli("test");
    cli.add({"--widget", "Load widget", "FILE", true});
    cli.add({"--frame", "Frame", "N"});
    cli.add({"--gl", "OpenGL", "", false, "backend"});
    cli.add({"--vk", "Vulkan", "", false, "backend"});
    CHECK(cli.parse(std::array{"--widget=a", "--widget", "b", "--frame", "3", "--", "-file"}));
    CHECK(cli.positional() == "-file");
    CHECK(cli.values("--widget") == std::vector<std::string>({"a", "b"}));
    int frame{};
    CHECK(cli.integer("--frame", frame, 0, 3) && frame == 3);
    CHECK(cli.parse(std::array{"--gl"}) && cli.selected("backend") == "--gl");
    CHECK(!cli.parse(std::array{"--gl", "--vk"}));
    CHECK(!cli.parse(std::array{"--widget", "--gl"}));
    CHECK(!cli.parse(std::array{"--unknown"}));
    CHECK(!cli.parse(std::array{"a", "b"}));
    CHECK(cli.parse(std::array{"--frame=1abc"}));
    CHECK(!cli.integer("--frame", frame, 0, 3) && frame == 3);
    CHECK(cli.parse(std::array{"-h"}) && cli.has("--help") && !cli.has("--frame") && cli.error().empty());
  }

  {
    glacier::DialogButtonBox box;
    box.setMetrics({});
    glacier::PushButton reset("Reset Page");
    glacier::PushButton ok("OK");
    glacier::PushButton cancel("Cancel");
    glacier::CheckBox remember("Remember");
    for (auto alignment : {glacier::DialogAlignment::Left, glacier::DialogAlignment::Center, glacier::DialogAlignment::Right, glacier::DialogAlignment::Split}) {
      box.setAlignment(alignment);
      for (float width : {650.f, 180.f}) {
        box.layout({10, 40, width, 36}, {&ok, &cancel, nullptr}, {&reset, nullptr, &remember});
        CHECK(reset.geometry().right() <= remember.geometry().x);
        if (alignment == glacier::DialogAlignment::Left) {
          CHECK(ok.geometry().x == 10);
          CHECK(cancel.geometry().right() <= reset.geometry().x + .01F);
          CHECK(remember.geometry().right() >= width + 9.99F);
          CHECK(remember.geometry().right() <= width + 10.01F);
        } else {
          CHECK(reset.geometry().x == 10);
          for (const auto* button : {&ok, &cancel}) {
            CHECK(remember.geometry().right() <= button->geometry().x);
            CHECK(button->geometry().right() <= width + 10.01F);
          }
        }
      }
    }

    glacier::DialogButtonBox::setUserAlignment(glacier::DialogAlignment::Right);
    box.setMetrics({.alignment = glacier::DialogAlignment::Center});
    box.previewAlignment({10, 40, 650, 36}, {&ok, &cancel}, glacier::DialogAlignment::Left);
    CHECK(ok.geometry().x == 10);
    box.previewAlignment({10, 40, 650, 36}, {&ok, &cancel}, {});
    CHECK(ok.geometry().x > 10 && cancel.geometry().right() < 660);
    box.layout({10, 40, 650, 36}, {&ok, &cancel});
    CHECK(cancel.geometry().right() == 660);
    glacier::DialogButtonBox::setUserAlignment({});
    remember.setVisible(false);
    box.layout({10, 40, 650, 36}, {}, {&remember, &reset});
    CHECK(reset.geometry().x == 10);
  }

  {
    glacier::Cursor cursor;
    cursor.setShape(glacier::Cursor::Shape::Text);
    cursor.request(glacier::Cursor::Shape::Pointer);
    cursor.pushOverride(glacier::Cursor::Shape::Move);
    cursor.pushOverride(glacier::Cursor::Shape::Wait);
    CHECK(cursor.shape() == glacier::Cursor::Shape::Wait);
    cursor.popOverride();
    CHECK(cursor.shape() == glacier::Cursor::Shape::Move);
    cursor.popOverride();
    CHECK(cursor.shape() == glacier::Cursor::Shape::Pointer);
    cursor.beginFrame();
    cursor.popOverride();
    CHECK(cursor.shape() == glacier::Cursor::Shape::Text);
  }

  {
    std::vector<glacier::Diagnostic> output;
    glacier::DiagnosticBag bag([&](const glacier::Diagnostic& entry) {
      output.push_back(entry);
    });

    bag.warning("No font for {}", "label");
    CHECK(!bag.hasErrors());
    bag.error("Missing map {:03}", 5);
    bag.info("{}", "{literal}");
    CHECK(bag.hasErrors() && bag.lastError() == "Missing map 005");
    CHECK(output.size() == 3 && output.back().message == "{literal}");
    CHECK(bag.entries()[0].severity == glacier::Diagnostic::Severity::Warning);
    bag.clear();
    CHECK(!bag.hasErrors() && bag.entries().empty() && bag.lastError().empty());
  }

  {
    using std::chrono_literals::operator""ms;
    const glacier::FrameClock::time_point start{};
    glacier::Transition<float> fade;
    CHECK(fade.sample(0.f, start, 100) == 0.f);
    CHECK(fade.sample(1.f, start, 100) == 0.f);
    CHECK(fade.sample(1.f, start + 50ms, 100) == .5f);
    CHECK(fade.sample(0.f, start + 50ms, 100) == .5f);
    CHECK(fade.sample(0.f, start + 100ms, 100) == .25f);
    CHECK(fade.sample(0.f, start + 150ms, 100) == 0.f);
    CHECK(fade.sample(1.f, start + 150ms, 0) == 1.f);
  }

  // 1. Signal & ScopedConnection safety
  glacier::Signal<int> onValue;
  int received = 0;
  {
    auto scoped = onValue.connectScoped([&](int v) {
      received += v;
    });

    onValue.emit(10);
    CHECK(received == 10);
  }

  onValue.emit(25);
  CHECK(received == 10);

  // 2. Object ownership tree & lookup
  glacier::Object root(nullptr, "root");
  auto* child = root.emplaceChild<glacier::Object>(nullptr, "child");
  auto* leaf = child->emplaceChild<glacier::PushButton>("Save");
  leaf->setObjectName("saveBtn");
  CHECK(root.findChild("saveBtn") == leaf);

  // 3. PushButton signal emission
  bool clicked = false;
  auto clickConn = leaf->clicked.connectScoped([&]() {
    clicked = true;
  });

  leaf->click();
  CHECK(clicked);

  {
    glacier::Dialog prompt("Title", {0, 0, 300, 200});
    prompt.setMovable(false);
    int rejected = 0;
    prompt.rejected.connect([&] {
      ++rejected;
    });

    auto mouse = [&](glacier::render::InputEventType type, float x) {
      return prompt.handleMove({.type = type, .x = x, .y = 14, .button = 1}, {0, 0, 500, 400});
    };

    CHECK(mouse(glacier::render::InputEventType::MouseDown, 285));
    CHECK(mouse(glacier::render::InputEventType::MouseUp, 150));
    CHECK(prompt.isOpen() && !rejected);
    prompt.setClosable(false);
    CHECK(!mouse(glacier::render::InputEventType::MouseDown, 285));
    prompt.setClosable(true);
    CHECK(mouse(glacier::render::InputEventType::MouseDown, 285));
    CHECK(mouse(glacier::render::InputEventType::MouseUp, 285));
    CHECK(!prompt.isOpen() && rejected == 1);
  }

  {
    using enum glacier::render::InputEventType;
    constexpr glacier::Rect frame{.width = 500, .height = 400};
    glacier::Dialog prompt("Resize", {.x = 100, .y = 100, .width = 300, .height = 200});
    prompt.setMovable(false);
    const auto send = [&](glacier::render::InputEventType type, float left, float top) {
      return prompt.handleMove({.type = type, .x = left, .y = top, .button = 1, .leftButtonHeld = true}, frame);
    };

    CHECK(!prompt.isResizable());
    CHECK(!send(MouseDown, 398, 298));
    prompt.setResizable(true);
    prompt.setMinimumSize({.width = 180, .height = 120});
    prompt.setMaximumSize({.width = 350, .height = 250});
    CHECK(send(MouseDown, 398, 298));
    CHECK(send(MouseMove, 418, 328));
    CHECK(send(MouseUp, 418, 328));
    constexpr glacier::Rect enlarged{.x = 100, .y = 100, .width = 320, .height = 230};
    CHECK(prompt.geometry() == enlarged);
    prompt.layoutIn(frame, {.width = 300, .height = 200});
    CHECK(prompt.geometry() == enlarged);
    CHECK(send(MouseDown, 102, 102));
    CHECK(send(MouseUp, 350, 300));
    constexpr glacier::Rect smallest{.x = 240, .y = 210, .width = 180, .height = 120};
    CHECK(prompt.geometry() == smallest);
    CHECK(send(MouseDown, 241, 250));
    CHECK(send(MouseMove, 0, 250));
    CHECK(send(FocusLost, 0, 250));
    CHECK(!send(MouseUp, 140, 250));
    constexpr glacier::Rect widest{.x = 70, .y = 210, .width = 350, .height = 120};
    CHECK(prompt.geometry() == widest);
  }

  // 4. VBoxLayout & GridLayout geometry
  glacier::Window window("Test", {0.0f, 0.0f, 300.0f, 200.0f});
  auto* vbox = window.setLayout<glacier::VBoxLayout>();
  vbox->setMargins(glacier::Margins::uniform(10.0f));
  vbox->setSpacing(6.0f);

  auto* lbl = window.emplaceChild<glacier::Label>("Title");
  auto* btn = window.emplaceChild<glacier::PushButton>("OK");
  vbox->addWidget(lbl);
  vbox->addStretch(1);
  vbox->addWidget(btn);

  window.setGeometry({0.0f, 0.0f, 300.0f, 200.0f});
  CHECK(lbl->geometry().x == 10.0f);
  CHECK(std::fabs(lbl->geometry().width - 280.0f) < 0.01f);

  glacier::Widget gridHost;
  auto* grid = gridHost.setLayout<glacier::GridLayout>();
  grid->setMargins(glacier::Margins::uniform(0.0f));
  grid->setSpacing(4.0f);
  auto* a = gridHost.emplaceChild<glacier::Label>("A");
  auto* b = gridHost.emplaceChild<glacier::LineEdit>("B");
  grid->addWidget(a, 0, 0);
  grid->addWidget(b, 0, 1);
  gridHost.setGeometry({0.0f, 0.0f, 300.0f, 40.0f});
  CHECK(b->geometry().x > a->geometry().right());

  // 5. Widget state & signals
  glacier::CheckBox cb("Active");
  cb.setGeometry({1, 2, 100, 28});
  const auto full = cb.sizeHint();
  cb.setIndicatorScale(.75f);
  CHECK((cb.indicatorRect() == glacier::Rect{1, 9.25f, 13.5f, 13.5f}));
  CHECK(cb.sizeHint().width < full.width && cb.sizeHint().height == full.height);
  cb.setIndicatorScale(0.f);
  CHECK(cb.indicatorScale() == .75f);
  cb.setIndicatorScale(1.f);
  bool toggledValue = false;
  auto cbConn = cb.toggled.connectScoped([&](bool v) {
    toggledValue = v;
  });

  cb.setChecked(true);
  CHECK(cb.isChecked() && toggledValue);
  CHECK(!cb.isTristate() && cb.checkState() == glacier::CheckState::Checked);
  cb.click();
  CHECK(!cb.isChecked() && !toggledValue && cb.checkState() == glacier::CheckState::Unchecked);
  cb.click();
  CHECK(cb.checkState() == glacier::CheckState::Checked && toggledValue);

  {
    using enum glacier::CheckState;
    glacier::CheckBox selection("Select all");
    glacier::AbstractButton& button = selection;
    std::vector<glacier::CheckState> states;
    selection.checkStateChanged.connect([&](glacier::CheckState state) {
      states.push_back(state);
    });

    std::vector<bool> toggles;
    button.toggled.connect([&](bool checked) {
      toggles.push_back(checked);
    });

    int clicks = 0;
    button.clicked.connect([&] {
      ++clicks;
    });

    selection.setTristate();
    button.click();
    CHECK(button.isChecked() && selection.checkState() == PartiallyChecked);
    button.click();
    CHECK(button.isChecked() && selection.checkState() == Checked);
    button.click();
    CHECK(!button.isChecked() && selection.checkState() == Unchecked);
    CHECK((states == std::vector<glacier::CheckState>{PartiallyChecked, Checked, Unchecked}));
    CHECK((toggles == std::vector<bool>{true, false}));
    CHECK(clicks == 3);

    selection.setTristate(false);
    selection.setCheckState(PartiallyChecked);
    selection.setCheckState(PartiallyChecked);
    CHECK(selection.isTristate() && states.size() == 4 && toggles.size() == 3);
    button.setChecked(true);
    CHECK(states.size() == 5 && states.back() == Checked && toggles.size() == 3);
    selection.setCheckState(PartiallyChecked);
    selection.setTristate(false);
    CHECK(!selection.isTristate() && selection.checkState() == Checked && toggles.size() == 3);
    selection.setCheckState(PartiallyChecked);
    selection.setEnabled(false);
    button.click();
    CHECK(selection.checkState() == PartiallyChecked && clicks == 3);
    button.setCheckable(false);
    selection.setCheckState(PartiallyChecked);
    CHECK(selection.checkState() == Unchecked && !button.isChecked() && !toggles.back());
  }

  glacier::Slider slider(0.0f, 10.0f, 5.0f);
  slider.setValue(99.0f);
  CHECK(std::fabs(slider.value() - 10.0f) < 0.001f);

  glacier::ComboBox combo;
  combo.addItem("One");
  combo.addItem("Two");
  combo.setCurrentIndex(1);
  CHECK(combo.currentText() == "Two");

  // 6. Glacial default theme + snowfield light preset
  const glacier::Theme glacierTheme = glacier::Theme::defaultTheme();
  CHECK(glacierTheme.palette.windowBg == glacier::Theme::dark().palette.windowBg);
  CHECK(glacierTheme.palette.accent == glacier::Theme::glacier().palette.accent);
  const glacier::Theme lightTheme = glacier::Theme::light();
  CHECK(glacierTheme.palette.windowBg != lightTheme.palette.windowBg);

  for (const auto& palette : {glacierTheme.palette, lightTheme.palette}) {
    for (const auto& background : {palette.base, palette.surfaceActive, palette.surfaceHover, palette.accent}) {
      const auto blue = glacier::TableView::readableRunColor(glacier::Color::fromHex(0x268bd2), background);
      CHECK(glacier::util::colorContrastRatio(blue, background) >= 4.5f);
      CHECK(blue.b > blue.r);
    }

    CHECK(glacier::TableView::readableRunColor(palette.textPrimary, palette.base) == palette.textPrimary);
    CHECK(glacier::util::colorContrastRatio(palette.textPrimary, palette.base) >= 4.5f);
    CHECK(glacier::util::colorContrastRatio(palette.textSecondary, palette.surface) >= 4.5f);
    CHECK(glacier::util::colorContrastRatio(palette.accentText, palette.accent) >= 4.5f);
  }

  // 7. Glacier utility helpers (non-rendering)
  CHECK(glacier::util::hashString("glacier_btn") == glacier::util::hashString("glacier_btn"));
  const std::uint32_t packed = glacier::util::packColorABGR32(glacierTheme.palette.accent);
  const glacier::Color unpacked = glacier::util::unpackColorABGR32(packed);
  CHECK(std::fabs(unpacked.r - glacierTheme.palette.accent.r) < 0.01f);
  glacier::util::TextFilter filter("ice");
  CHECK(filter.passFilter("Glacier Ice Theme"));
  CHECK(!filter.passFilter("Desert Sand"));

  // 8. Default graphics API and separate GPU primitives
  glacier::render::RendererConfig cfg{};
  CHECK(cfg.backend == glacier::render::defaultBackend());
  if (cfg.backend == glacier::render::BackendType::Unavailable) {
    cfg.backend = glacier::render::BackendType::Null;
  }

  cfg.initialWidth = 800;
  cfg.initialHeight = 600;
  cfg.windowTitle = "UnitTestWindow";

  glacier::render::Renderer defaultRenderer(cfg);
  CHECK(defaultRenderer.isValid());
  CHECK(defaultRenderer.device().backendType() == cfg.backend);
  CHECK(defaultRenderer.window().width() == 800 && defaultRenderer.window().height() == 600);
  CHECK(defaultRenderer.vertexBuffer().type() == glacier::render::BufferType::Vertex);
  CHECK(defaultRenderer.indexBuffer().type() == glacier::render::BufferType::Index);
  CHECK(defaultRenderer.uniformBuffer().type() == glacier::render::BufferType::Uniform);
  CHECK(defaultRenderer.uiShaderProgram().isLinked());
  CHECK(defaultRenderer.uiPipeline().shaderProgram() == &defaultRenderer.uiShaderProgram());
  CHECK(defaultRenderer.whiteTexture().width() == 1 && defaultRenderer.whiteTexture().height() == 1);

  {
    using enum glacier::render::InputEventType;
    using std::chrono_literals::operator""ms;
    glacier::ToolTip tips;
    tips.setDelay(300ms);
    glacier::Widget root;
    const glacier::Rect viewport{20, 30, 520, 360};
    root.setGeometry(viewport);
    root.setToolTip("Parent");
    auto* child = root.emplaceChild<glacier::Widget>();
    child->setGeometry({460, 330, 80, 60});
    child->setToolTip("Bottom right\nSecond line");
    const auto frame = [&](const glacier::Widget& widget, std::chrono::milliseconds elapsed) {
      defaultRenderer.beginFrame(glacierTheme);
      tips.track(widget);
      tips.render(defaultRenderer, glacierTheme, viewport, glacier::FrameClock::time_point{} + elapsed);
      defaultRenderer.endFrame();
    };

    tips.handleEvent({.type = MouseMove, .x = 530, .y = 380});
    frame(root, 0ms);
    frame(root, 299ms);
    CHECK(!tips.isVisible());
    frame(root, 300ms);
    CHECK(tips.isVisible());
    const auto multiline = tips.geometry();
    CHECK(multiline.right() <= viewport.right() && multiline.bottom() < 380);
    child->setVisible(false);
    frame(root, 301ms);
    CHECK(!tips.isVisible());
    frame(root, 601ms);
    CHECK(tips.isVisible() && tips.geometry().height < multiline.height);
    tips.handleEvent({.type = MouseDown, .button = 1});
    frame(root, 1000ms);
    CHECK(!tips.isVisible());

    tips.handleEvent({.type = MouseUp, .button = 1});
    glacier::Action first("First");
    first.setToolTip("One");
    glacier::Action second("Second");
    second.setToolTip("Two");
    glacier::ToolBar bar;
    bar.setMovable(false);
    bar.addAction(&first);
    bar.addAction(&second);
    bar.setGeometry({20, 30, 500, 40});
    tips.handleEvent({.type = MouseMove, .x = 35, .y = 40});
    frame(bar, 1200ms);
    frame(bar, 1500ms);
    CHECK(tips.isVisible());
    float x = 35;
    while (x < 520 && bar.actionAt({x, 40}) != &second) {
      ++x;
    }

    CHECK(x < 520);
    tips.handleEvent({.type = MouseMove, .x = x, .y = 40});
    frame(bar, 1501ms);
    CHECK(!tips.isVisible());
    frame(bar, 1801ms);
    CHECK(tips.isVisible());
    for (auto event : {KeyEscape, MouseWheel, MouseLeave, FocusLost}) {
      tips.handleEvent({.type = event});
      CHECK(!tips.isVisible());
      tips.handleEvent({.type = MouseMove, .x = 35, .y = 40});
      frame(bar, 2000ms);
      frame(bar, 2300ms);
      CHECK(tips.isVisible());
    }

    tips.handleEvent({.type = MouseMove, .x = 35, .y = 40, .leftButtonHeld = true});
    frame(bar, 3000ms);
    CHECK(!tips.isVisible());
  }

  defaultRenderer.beginFrame(glacierTheme);
  window.render(defaultRenderer, glacierTheme);
  defaultRenderer.endFrame();

  const auto& stats = defaultRenderer.lastFrameStats();
  CHECK(stats.drawCalls > 0);
  CHECK(stats.indexCount >= stats.drawCalls * 3);
  CHECK(stats.bufferUploads >= 3);

  {
    auto& target = defaultRenderer.window();
    using enum glacier::render::RenderStage;
    std::string order;
    target.schedule({Overlay, [&](auto&, auto&) {
                       order += 'b';
                     }});
    target.schedule({AfterPresent, [&](auto&, auto&) {
                       order += 'd';
                     }});
    target.schedule({Background, [&](auto&, auto& win) {
                       order += 'a';
                       win.schedule({Background, [&](auto&, auto&) {
                                       order += 'c';
                                     }});
                     }});
    defaultRenderer.beginFrame(glacierTheme);
    defaultRenderer.endFrame(false);
    CHECK(order == "ab");
    defaultRenderer.beginFrame(glacierTheme);
    defaultRenderer.endFrame();
    CHECK(order == "abcd");
  }

  {
    using enum glacier::render::InputEventType;
    glacier::Widget panel;
    auto* first = panel.emplaceChild<glacier::RadioButton>("Stereo");
    auto* second = panel.emplaceChild<glacier::RadioButton>("Mono");
    auto* disabled = panel.emplaceChild<glacier::PushButton>("Disabled");
    disabled->setEnabled(false);
    auto* dial = panel.emplaceChild<glacier::Dial>();
    glacier::ScrollArea area;
    glacier::Widget shortContent;
    area.setGeometry({0, 0, 200, 100});
    area.setContentWidget(&shortContent);
    CHECK(area.scrollbarTrackRect().height == 0 && shortContent.geometry().width == 200);
    area.setAutoHideScrollBar(false);
    CHECK(area.scrollbarThumbRect().height > 0 && shortContent.geometry().width == 190);
    auto* bar = panel.emplaceChild<glacier::ScrollBar>(glacier::Orientation::Horizontal);
    bar->setRange(0, 0);
    CHECK(!bar->isVisible());
    bar->setAutoHide(false);
    CHECK(bar->isVisible());
    bar->setAutoHide(true);
    bar->setRange(0, 100);
    CHECK(bar->isVisible());
    glacier::FocusChain chain(panel);
    const auto key = [&](glacier::render::InputEventType type, bool shift = false) {
      return chain.handleEvent(defaultRenderer, {.type = type, .shift = shift});
    };

    CHECK(key(KeyTab) && chain.current() == first);
    CHECK(key(KeySpace) && first->isChecked());
    CHECK(key(KeyRight) && second->isChecked() && !first->isChecked());
    CHECK(key(KeyTab) && chain.current() == dial);
    CHECK(key(KeyEnd) && dial->value() == dial->maximum());
    CHECK(key(KeyLeft) && dial->value() == 99);
    CHECK(key(KeyTab) && chain.current() == bar);
    CHECK(key(KeyTab, true) && chain.current() == dial);
    CHECK(key(KeyHome) && dial->value() == dial->minimum());

    glacier::ActionGroup modes;
    glacier::Action one("One");
    glacier::Action two("Two");
    modes.addAction(&one);
    modes.addAction(&two);
    one.trigger();
    two.trigger();
    CHECK(!one.isChecked() && modes.checkedAction() == &two);
    one.setDecoration("Ctrl+1");
    CHECK(one.decorationText() == "Ctrl+1");
    glacier::MenuBar menus;
    auto* menu = menus.addMenu("Mode");
    menu->addAction(&one);
    menu->addAction(&two);
    CHECK(menus.handleKey({.type = KeyMenu}));
    CHECK(menus.handleKey({.type = KeyEnter}));
    CHECK(menus.openMenuIndex() == -1 && modes.checkedAction() == &one);
  }

  // 9. Drop-in custom backend registration test
  glacier::render::BackendRegistry::instance().registerBackend(glacier::render::BackendType::Custom, "MockDropIn", []() {
    return std::make_unique<glacier::render::NullRenderDevice>();
  });

  glacier::render::RendererConfig customCfg{};
  customCfg.backend = glacier::render::BackendType::Custom;
  customCfg.customBackendName = "MockDropIn";
  glacier::render::Renderer customRenderer(customCfg);
  CHECK(customRenderer.device().backendType() == glacier::render::BackendType::Null);

  // 10. Modular Hi-DPI / DisplayMetrics across macOS, Wayland, X11, Windows
  const auto macRetina = glacier::render::DisplayMetrics::computeFromPlatform(1280, 720, 2560, 1440, 2.0f, 1.0f, glacier::render::PlatformKind::MacOS);
  CHECK(std::fabs(macRetina.effectiveContentScale() - 2.0f) < 0.001f);
  CHECK(std::fabs(macRetina.framebufferScale().x - 2.0f) < 0.001f);
  const glacier::Vec2 px = macRetina.logicalToPixel(glacier::Vec2{100.0f, 50.0f});
  CHECK(std::fabs(px.x - 200.0f) < 0.001f && std::fabs(px.y - 100.0f) < 0.001f);
  const glacier::Vec2 back = macRetina.pixelToLogical(px);
  CHECK(std::fabs(back.x - 100.0f) < 0.001f && std::fabs(back.y - 50.0f) < 0.001f);

  const auto waylandFrac = glacier::render::DisplayMetrics::computeFromPlatform(1280, 720, 1920, 1080, 1.5f, 1.5f, glacier::render::PlatformKind::Wayland);
  CHECK(std::fabs(waylandFrac.effectiveContentScale() - 1.5f) < 0.001f);

  const auto x11Dpi = glacier::render::DisplayMetrics::computeFromPlatform(1280, 720, 1280, 720, 1.0f, 1.75f, glacier::render::PlatformKind::X11);
  CHECK(std::fabs(x11Dpi.effectiveContentScale() - 1.75f) < 0.001f);

  const auto winPerMon = glacier::render::DisplayMetrics::computeFromPlatform(1280, 720, 1280, 720, 1.0f, 1.25f, glacier::render::PlatformKind::Windows);
  CHECK(std::fabs(winPerMon.effectiveContentScale() - 1.25f) < 0.001f);

  const auto physOnly = glacier::render::DisplayMetrics::computeFromPlatform(1280, 720, 2560, 1440, 2.0f, 1.5f, glacier::render::PlatformKind::MacOS, glacier::render::HiDpiMode::PhysicalPixels);
  CHECK(std::fabs(physOnly.effectiveContentScale() - 1.0f) < 0.001f);
  CHECK(defaultRenderer.window().displayMetrics().platform == glacier::render::PlatformKind::Headless);
  defaultRenderer.window().setHiDpiMode(glacier::render::HiDpiMode::DisplayScaleOnly);
  CHECK(defaultRenderer.window().displayMetrics().mode == glacier::render::HiDpiMode::DisplayScaleOnly);
  const auto zoomedWin = glacier::render::DisplayMetrics::computeFromPlatform(1280, 720, 1280, 720, 1.0f, 1.0f, glacier::render::PlatformKind::X11, glacier::render::HiDpiMode::Auto, 1.5f);
  CHECK(std::fabs(zoomedWin.effectiveRenderScale().x - 1.5f) < 0.001f);
  CHECK(std::fabs(zoomedWin.logicalViewportWidth() - (1280.0f / 1.5f)) < 0.5f);

  {
    using enum glacier::render::InputEventType;
    auto language = glacier::LanguageDefinition::parse(R"({"name":"Test","keywords":["void"],"lineComment":"//","indentation":4})");
    CHECK(language && language->keywords.contains("void"));
    CHECK(!glacier::LanguageDefinition::parse(R"({"name":"bad","indentation":0})"));
    CHECK(!glacier::LanguageDefinition::parse("{"));
    glacier::ScriptEditor script;
    script.setGeometry({10, 10, 460, 170});
    CHECK(script.lineNumbersVisible());
    script.setLineNumbersVisible(false);
    CHECK(!script.lineNumbersVisible());
    script.setText("abcd");
    CHECK(script.handleEvent({.type = MouseDown, .x = 39, .y = 21, .button = 1}) && script.cursorPosition() > 0);
    script.setLineNumbersVisible(true);
    CHECK(script.handleEvent({.type = MouseDown, .x = 39, .y = 21, .button = 1}) && script.cursorPosition() == 0);
    script.setLanguage(*language);
    script.setFocused(true);
    script.setText("void test() {");
    CHECK(script.handleEvent({.type = KeyEnd}));
    CHECK(script.handleEvent({.type = KeyEnter}));
    CHECK(script.handleEvent({.type = KeyTab}));
    CHECK(script.handleEvent({.type = TextInput, .text = "// 氷"}));
    CHECK(script.handleEvent({.type = KeyBackspace}));
    CHECK(script.text() == "void test() {\n    // ");
    CHECK(script.handleEvent({.type = KeyHome, .shift = true}));
    CHECK(script.handleEvent({.type = TextInput, .text = "}"}));
    CHECK(script.text() == "void test() {\n}");
    defaultRenderer.beginFrame(glacierTheme);
    script.render(defaultRenderer, glacierTheme);
    defaultRenderer.endFrame();
  }

  // 11. Default application font
  glacier::FontManager fonts;
  CHECK(fonts.isValid());
  CHECK(fonts.defaultFont().family == glacier::FontManager::skFlagshipFamily);
  {
    auto invalid = fonts.defaultFont();
    invalid.family = "Glacier UI Nonexistent";
    CHECK(fonts.metrics(invalid).lineHeight == 0 && fonts.shape("missing", invalid).glyphs.empty());
    CHECK(fonts.diagnostics().hasErrors());
    const auto size = fonts.diagnostics().entries().size();
    CHECK(fonts.shape("missing", invalid).glyphs.empty() && fonts.diagnostics().entries().size() == size);
    const auto glyph = fonts.shape("A").glyphs.front();
    invalid = fonts.defaultFont();
    for (float pixels : {0.f, -1.f, 257.f, std::numeric_limits<float>::quiet_NaN()}) {
      invalid.pointSize = pixels;
      CHECK(fonts.shape("size", invalid).glyphs.empty());
      CHECK(fonts.rasterize(glyph, invalid).width == 0);
    }

    glacier::ShapingOptions bad;
    bad.features = {"? invalid feature !"};
    CHECK(fonts.shape("feature", fonts.defaultFont(), bad).glyphs.empty());
    CHECK(fonts.isValid() && !fonts.shape("A").glyphs.empty());
  }

  CHECK(fonts.defaultFont().assetPath == glacier::FontManager::skFlagshipPath);
  CHECK(fonts.defaultHinting() == glacier::FontHinting::Full);
  CHECK(glacier::fontHintingName(fonts.defaultHinting()) == "Full");

  CHECK(fonts.defaultFont().family == "Noto Sans");
  CHECK(fonts.findFont("Noto Sans", glacier::FontWeight::Bold, true)->italic);
  CHECK(fonts.measureText("WWW").width > fonts.measureText("iii").width);
  const auto ligature = fonts.shape("ffi");
  glacier::ShapingOptions options;
  options.features = {"liga=0"};
  CHECK(ligature.usedHarfBuzz && ligature.glyphs.size() < fonts.shape("ffi", fonts.defaultFont(), options).glyphs.size());
  CHECK(ligature.glyphs.front().cluster == 0);
  const auto mixed = fonts.shape("Aسلامසි");
  CHECK(mixed.glyphs.front().faceId != mixed.glyphs.back().faceId);
  for (const auto& glyph : mixed.glyphs) {
    CHECK(glyph.glyphId != 0);
    CHECK(!fonts.rasterize(glyph, fonts.defaultFont()).coverage.empty());
  }

  auto dynamicFont = fonts.defaultFont();
  dynamicFont.hinting = glacier::FontHinting::Slight;
  for (float size : {14.f, 24.5f, 28.f, 14.f}) {
    dynamicFont.pointSize = size;
    dynamicFont.supersample = true;
    auto source = dynamicFont;
    source.pointSize *= 2;
    source.supersample = false;
    const auto run = fonts.shape("jA ", dynamicFont);
    for (const auto& glyph : run.glyphs) {
      const auto small = fonts.rasterize(glyph, dynamicFont);
      const auto large = fonts.rasterize(glyph, source);
      CHECK(small.coverage.size() == small.width * small.height);
      for (unsigned y = 0; y < small.height; ++y) {
        for (unsigned x = 0; x < small.width; ++x) {
          unsigned sum = 0;
          for (int i = 0; i < 4; ++i) {
            int sx = 2 * (int(x) + small.left) - large.left + i % 2;
            int sy = 2 * (int(y) - small.top) + large.top + i / 2;
            if (sx >= 0 && sx < int(large.width) && sy >= 0 && sy < int(large.height)) {
              sum += large.coverage[sy * large.width + sx];
            }
          }

          CHECK(small.coverage[y * small.width + x] == (sum + 2) / 4);
        }
      }
    }

    dynamicFont.supersample = false;
    CHECK(fonts.shape("jA ", dynamicFont).totalAdvance == run.totalAdvance);
  }

  // Reference clusters shaped directly with HarfBuzz and the bundled Noto Sans Sinhala Regular.
  CHECK(fonts.registerFont({.family = "Noto Sans Sinhala", .assetPath = "assets/fonts/NotoSansSinhala-Regular.ttf"}));
  const auto checkSinhala = [&](std::string_view text, std::initializer_list<unsigned> glyphs) {
    for (float scale : {1.f, 1.75f, 2.f}) {
      auto font = fonts.defaultFont();
      font.pointSize *= scale;
      const auto run = fonts.shape(text, font);
      CHECK(run.script == glacier::TextScript::Sinhala);
      CHECK(run.usedHarfBuzz && run.direction == glacier::TextDirection::LeftToRight);
      CHECK(run.glyphs.size() == glyphs.size());
      auto expected = glyphs.begin();
      for (const auto& glyph : run.glyphs) {
        CHECK(glyph.cluster == 0);
        CHECK(glyph.glyphId == *expected);
        ++expected;
        CHECK(glyph.faceId != mixed.glyphs.front().faceId);
        CHECK(!fonts.rasterize(glyph, font).coverage.empty());
      }
    }
  };

  checkSinhala("ශ්‍රී", {58, 130, 96});
  checkSinhala("ක්‍ර", {23, 130});
  checkSinhala("කෙ", {114, 23});
  checkSinhala("කො", {114, 23, 82});
  checkSinhala("කෞ", {114, 23, 120});
  checkSinhala("කු", {209});
  for (const auto& glyph : fonts.shape("UI ආයුබෝවන්! ශ්‍රී ලංකාව • සිංහල භාෂාව").glyphs) {
    CHECK(glyph.glyphId != 0);
  }

  auto custom = fonts.defaultFont();
  custom.family = "Custom";
  CHECK(fonts.registerFont(custom));
  custom.pointSize = 24;
  CHECK(fonts.setDefaultFont(custom));
  CHECK(fonts.measureText("ffi").width > ligature.totalAdvance);
  CHECK(!fonts.removeFamily("Custom"));
  CHECK(fonts.setDefaultFont(glacier::FontDescriptor{}));
  CHECK(fonts.removeFamily("Custom"));
  custom.assetPath = "missing-font.ttf";
  CHECK(!fonts.registerFont(custom));
  CHECK(!fonts.setFallbackFamilies({"Unknown"}));
  CHECK(fonts.setFallbackFamilies({}));
  CHECK(fonts.fallbackFamilies().empty());
  CHECK(fonts.shape("\U0010FFFF").glyphs.front().glyphId == 0);

  const auto checkImage = glacier::Image::loadPNG("assets/icons/apply.png");
  CHECK(!checkImage.isNull() && checkImage.width() == 64);
  CHECK(glacier::Image::loadPNG("missing.png").isNull());
  CHECK(glacier::Image::fromRGBA8(2, 2, {}).isNull());
  glacier::PushButton iconButton;
  iconButton.setIcon(checkImage);
  CHECK(iconButton.sizeHint() == (glacier::Size{28, 28}));
  iconButton.setIconSize({32, 32});
  CHECK(iconButton.sizeHint() == (glacier::Size{44, 44}));
  iconButton.setText("Confirm selection");
  const auto combined = iconButton.sizeHint();
  iconButton.setIcon({});
  CHECK(combined.width == iconButton.sizeHint().width + 38);
  {
    const auto theme = glacier::Theme::glacier();
    glacier::PushButton mode("Passage");
    mode.setCheckable(true);
    const auto appearance = [&] {
      return mode.styled(theme, "PushButton", {}, false, mode.isChecked());
    };

    const auto idle = appearance();
    mode.click();
    const auto selected = appearance();
    CHECK(selected.background != idle.background);
    CHECK(selected.foreground == theme.palette.accentText);
    mode.setHovered(true);
    const auto hover = appearance();
    CHECK(hover.background != selected.background && hover.background != idle.background);
    mode.setPressed(true);
    CHECK(appearance().background == theme.palette.accent);
    mode.setPressed(false);
    mode.setEnabled(false);
    CHECK(appearance().foreground == theme.palette.textDisabled);
    CHECK(appearance().background == theme.palette.surface);
    mode.setEnabled(true);
    mode.setHovered(false);
    CHECK(appearance().background == selected.background);
    CHECK(mode.setStyleSheet("PushButton:checked { background: #112233; }"));
    CHECK(appearance().background == glacier::Color::fromHex(0x112233));
    mode.click();
    CHECK(appearance().background == idle.background);
  }

  glacier::Theme sheetTheme = glacier::Theme::dark();
  CHECK(sheetTheme.setStyleSheet(R"(
    PushButton, Label {
      color: #fff;
    }

    PushButton#commit:hover {
      background: #08c;
      border: 2px solid #112233;
      border-radius: 6px;
    }

    PushButton {
      background: #111;
    }
  )"));
  iconButton.setObjectName("commit");
  CHECK(iconButton.styled(sheetTheme, "PushButton", {}).background.toABGR32() == glacier::Color::fromHex(0x111111).toABGR32());
  iconButton.setHovered(true);
  auto style = iconButton.styled(sheetTheme, "PushButton", {});
  CHECK(style.background.toABGR32() == glacier::Color::fromHex(0x0088cc).toABGR32());
  CHECK(style.border.toABGR32() == glacier::Color::fromHex(0x112233).toABGR32());
  CHECK(style.radius == 6 && style.borderWidth == 2);
  CHECK(iconButton.setStyleSheet("border-radius: 3px;"));
  CHECK(!iconButton.setStyleSheet("border-radius: -4px;"));
  CHECK(iconButton.styled(sheetTheme, "PushButton", {}).radius == 3);
  CHECK(iconButton.setStyleSheet(""));
  CHECK(iconButton.styled(sheetTheme, "PushButton", {}).radius == 6);

  {
    glacier::Widget panel;
    auto* group = panel.emplaceChild<glacier::GroupBox>("Scope");
    auto* direct = group->emplaceChild<glacier::PushButton>("Direct");
    auto* nested = group->emplaceChild<glacier::Widget>()->emplaceChild<glacier::PushButton>("Nested");
    auto* outside = panel.emplaceChild<glacier::PushButton>("Outside");
    group->registerStyleProperty("outline", [](std::span<const glacier::CssToken> tokens) -> glacier::StyleSheet::Handler {
      if (tokens.size() != 1 || tokens.front().kind != glacier::CssKind::String) {
        return {};
      }

      return [](glacier::ControlStyle& style) {
        style.borderWidth = 4;
      };
    });

    CHECK(group->setStyleSheet(R"css(
      GroupBox AbstractButton {
        border-radius: 8px;
      }

      GroupBox > PushButton {
        outline: "solid; icy";
      }
    )css"));
    const auto resolve = [&](glacier::Widget* widget) {
      return widget->styled(sheetTheme, widget->styleType(), {});
    };

    CHECK(resolve(direct).radius == 8 && resolve(direct).borderWidth == 4);
    CHECK(resolve(nested).radius == 8 && resolve(nested).borderWidth == 0);
    CHECK(resolve(outside).radius == 0);
    CHECK(direct->setStyleSheet("border-radius: 2px;"));
    CHECK(resolve(direct).radius == 2);
    CHECK(!group->setStyleSheet("PushButton { outline: /* unfinished"));
    CHECK(resolve(direct).borderWidth == 4);
  }

  // 12. Qt Core: Variant, Property, Action, UndoStack, Timer, Settings
  glacier::Variant vStr(std::string("Glacier"));
  CHECK(vStr.isValid() && vStr.valueOr<std::string>({}) == "Glacier");

  glacier::Property<int> prop(5);
  int propSeen = 0;
  auto propConn = prop.changed.connectScoped([&](const int& val) {
    propSeen = val;
  });

  prop.setValue(42);
  CHECK(propSeen == 42);

  glacier::Action saveAct("Save");
  saveAct.setShortcut("Ctrl+S");
  bool actTriggered = false;
  auto actConn = saveAct.triggered.connectScoped([&](bool) {
    actTriggered = true;
  });

  saveAct.trigger();
  CHECK(actTriggered);

  struct IncCmd final : glacier::UndoCommand {
    int& target;

    explicit IncCmd(int& t)
    : glacier::UndoCommand("Inc")
    , target(t) {}

    void undo() override {
      --target;
    }

    void redo() override {
      ++target;
    }
  };

  int counter = 0;
  glacier::UndoStack undoStack;
  undoStack.push(std::make_unique<IncCmd>(counter));
  CHECK(counter == 1 && undoStack.canUndo());
  undoStack.undo();
  CHECK(counter == 0 && undoStack.canRedo());
  undoStack.redo();
  CHECK(counter == 1);

  glacier::Timer timer(0.5);
  int ticks = 0;
  auto tConn = timer.timeout.connectScoped([&]() {
    ++ticks;
  });

  timer.start();
  timer.tick(0.6);
  CHECK(ticks == 1);

  glacier::Settings settings;
  settings.setValue("theme", "glacier");
  glacier::Settings loaded;
  loaded.deserialize(settings.serialize());
  CHECK(loaded.value("theme") == "glacier");

  {
    using enum glacier::render::InputEventType;
    using Area = glacier::ToolBar::Area;
    glacier::ToolBarManager tools;
    auto& first = tools.addToolBar("First");
    auto& second = tools.addToolBar("Second");
    auto& bottom = tools.addToolBar("Bottom", Area::Bottom);
    auto& left = tools.addToolBar("Left", Area::Left);
    auto& right = tools.addToolBar("Right", Area::Right);
    const glacier::Rect workspace{10, 26, 800, 600};
    const auto free = tools.layoutIn(workspace);
    CHECK(first.geometry().right() < second.geometry().x);
    CHECK(free.y == first.geometry().bottom() && free.bottom() == bottom.geometry().y);
    CHECK(free.x == left.geometry().right() && free.right() == right.geometry().x);
    const auto mouse = [&](glacier::render::InputEventType type, float x, float y) {
      return tools.handleEvent(defaultRenderer, {.type = type, .x = x, .y = y, .button = 1});
    };

    CHECK(mouse(MouseDown, second.geometry().x + 5, 40));
    CHECK(mouse(MouseMove, 12, 40));
    const auto preview = second.dropPreview();
    CHECK(preview.x == workspace.x && first.geometry().x == workspace.x);
    CHECK(mouse(MouseUp, 12, 40));
    CHECK(second.geometry() == preview && second.geometry().right() < first.geometry().x);
    CHECK(tools.layoutIn({10, 26, 110, 600}).y > free.y);
    first.setVisible(false);
    CHECK(tools.layoutIn(workspace) == free);
    CHECK(mouse(MouseDown, 15, 40));
    CHECK(mouse(MouseMove, 300, 610));
    const auto lower = second.dropPreview();
    CHECK(mouse(MouseUp, 300, 610));
    CHECK(second.dockArea() == Area::Bottom && second.geometry() == lower);
    CHECK(tools.removeToolBar(bottom));
    CHECK(tools.toolBars().size() == 4);
  }

  // 13. Extra Qt widgets: SpinBox, ProgressBar, Splitter, TreeView, TableView, MenuBar, ToolBar, StatusBar, Dialog
  glacier::SpinBox spin(0, 10, 3);
  spin.setGeometry({0.0f, 0.0f, 140.0f, 28.0f});
  CHECK(spin.plusButtonRect().bottom() == spin.minusButtonRect().y);
  CHECK(spin.plusButtonRect().right() == spin.geometry().right());
  CHECK(!spin.handleClick({10.0f, 14.0f}));
  CHECK(spin.value() == 3);
  spin.stepUp();
  CHECK(spin.value() == 4);

  glacier::ProgressBar progress(0.0f, 100.0f, 50.0f);
  CHECK(std::fabs(progress.progress() - 0.5f) < 0.001f);

  glacier::TreeView tree;
  tree.addRootItem("Scene").children.push_back(glacier::TreeNode{"Player", true, {}});
  tree.setSelectedRow(1);
  CHECK(tree.selectedRow() == 1);
  tree.setBranchRadius(-1.f);
  CHECK(tree.branchRadius() == 0.f);
  tree.setBranchRadius(100.f);
  CHECK(tree.branchRadius() == glacier::TreeView::skRowHeight * .5f);
  tree.setBranchRadius(6.f);
  CHECK(tree.branchRadius() == 6.f);
  tree.setGeometry({0, 0, 200, 160});
  tree.roots()[0].children[0].children.push_back(glacier::TreeNode{"Sword"});
  tree.roots()[0].children[0].children[0].children.push_back(glacier::TreeNode{"Gem"});
  tree.roots()[0].children.push_back(glacier::TreeNode{"Camera"});
  CHECK(tree.rowLabel(3) == "Gem" && tree.rowLabel(4) == "Camera");
  CHECK(tree.rowLabel(2) == "Sword" && tree.rowAt({50, 50}) == 2);
  CHECK(tree.handleClick({48, 34}) && tree.selectedRow() == 1 && tree.rowLabel(2) == "Sword");
  CHECK(tree.handleClick({29, 34}) && tree.rowLabel(2) == "Camera" && tree.rowLabel(3).empty());
  CHECK(tree.handleClick({29, 34}) && tree.rowLabel(2) == "Sword");
  glacier::TableView columns;
  columns.setHeaders({"Name", "ID", "Location"});
  columns.setGeometry({0, 0, 300, 120});
  columns.setColumnWidth(1, 48);
  columns.setColumnWidth(2, 92);
  columns.setColumnAlignment(1, glacier::Alignment::Trailing);
  CHECK(columns.columnWidth(0) == 160 && columns.columnWidth(1) == 48 && columns.columnAlignment(1) == glacier::Alignment::Trailing);
  CHECK(!columns.columnsResizable() && columns.columnWidth(-1) == 0 && columns.columnWidth(3) == 0);
  columns.setColumnsResizable(true);
  CHECK(columns.handleScrollBarEvent({.type = glacier::render::InputEventType::MouseDown, .x = 208, .y = 12, .button = 1}));
  CHECK(columns.handleScrollBarEvent({.type = glacier::render::InputEventType::MouseMove, .x = 225, .y = 12}));
  CHECK(columns.handleScrollBarEvent({.type = glacier::render::InputEventType::MouseUp, .x = 225, .y = 12, .button = 1}));
  CHECK(columns.columnWidth(1) == 65 && columns.columnWidth(2) == 75 && columns.columnWidth(0) == 160);
  CHECK(columns.columnResizeArea() == glacier::ColumnResizeArea::FullHeight);
  columns.addRow({"Potion", "1", "12, 3"});
  columns.setSelectedRow(0);
  CHECK(columns.handleScrollBarEvent({.type = glacier::render::InputEventType::MouseDown, .x = 224, .y = 119, .button = 1}));
  CHECK(columns.handleScrollBarEvent({.type = glacier::render::InputEventType::MouseMove, .x = 234, .y = 150, .leftButtonHeld = true}));
  CHECK(columns.handleScrollBarEvent({.type = glacier::render::InputEventType::MouseUp, .x = 234, .y = 150, .button = 1}));
  CHECK(columns.columnWidth(1) == 75 && columns.columnWidth(2) == 65 && columns.selectedRow() == 0);
  glacier::setDefaultColumnResizeArea(glacier::ColumnResizeArea::HeaderOnly);
  CHECK(!columns.handleScrollBarEvent({.type = glacier::render::InputEventType::MouseDown, .x = 235, .y = 70, .button = 1}));
  columns.setHeaderVisible(false);
  CHECK(!columns.handleScrollBarEvent({.type = glacier::render::InputEventType::MouseDown, .x = 235, .y = 2, .button = 1}));
  columns.setColumnResizeArea(glacier::ColumnResizeArea::FullHeight);
  CHECK(columns.handleScrollBarEvent({.type = glacier::render::InputEventType::MouseDown, .x = 235, .y = 105, .button = 1}));
  CHECK(!columns.handleScrollBarEvent({.type = glacier::render::InputEventType::MouseMove, .x = 201, .y = 105, .leftButtonHeld = false}));
  CHECK(columns.columnWidth(1) == 75);
  columns.setColumnResizeArea(std::nullopt);
  CHECK(columns.columnResizeArea() == glacier::ColumnResizeArea::HeaderOnly);
  glacier::setDefaultColumnResizeArea(glacier::ColumnResizeArea::FullHeight);
  glacier::TreeView properties;
  properties.setGeometry({10, 10, 320, 84});
  properties.setHeaders({"Name", "Value", "Type"});
  properties.setFirstColumnWidth(120);
  auto& propertyRoot = properties.addRootItem("Globals");
  propertyRoot.columns = {"4", "Object"};
  for (int i = 0; i < 4; ++i) {
    propertyRoot.children.push_back(glacier::TreeNode{std::to_string(i), true, {}, {"true", "Boolean"}});
  }

  CHECK(properties.rowCount() == 5 && properties.columnCount() == 3);
  CHECK(properties.columnWidth(1) == 98 && properties.cellText(3, 2) == "Boolean");
  properties.setColumnsResizable(true);
  properties.setColumnAlignment(2, glacier::Alignment::Center);
  CHECK(properties.columnAlignment(2) == glacier::Alignment::Center);
  CHECK(properties.handleEvent({.type = glacier::render::InputEventType::MouseDown, .x = 132, .y = 20, .button = 1}));
  CHECK(properties.handleEvent({.type = glacier::render::InputEventType::MouseUp, .x = 142, .y = 20, .button = 1}));
  CHECK(properties.columnWidth(0) == 130 && properties.columnWidth(1) == 88 && properties.columnWidth(2) == 98);
  const int selected = properties.selectedRow();
  CHECK(properties.handleEvent({.type = glacier::render::InputEventType::MouseDown, .x = 142, .y = 92, .button = 1}));
  CHECK(properties.handleEvent({.type = glacier::render::InputEventType::MouseUp, .x = 152, .y = 92, .button = 1}));
  CHECK(properties.columnWidth(0) == 140 && properties.selectedRow() == selected);
  properties.setColumnResizeArea(glacier::ColumnResizeArea::HeaderOnly);
  CHECK(!properties.handleScrollBarEvent({.type = glacier::render::InputEventType::MouseDown, .x = 152, .y = 60, .button = 1}));
  CHECK(properties.handleScrollBarEvent({.type = glacier::render::InputEventType::MouseDown, .x = 152, .y = 12, .button = 1}));
  CHECK(properties.handleScrollBarEvent({.type = glacier::render::InputEventType::MouseUp, .x = 142, .y = 12, .button = 1}));
  CHECK(properties.columnWidth(0) == 130);
  CHECK(properties.rowAt({20, 30}) == -1);
  CHECK(properties.handleEvent({.type = glacier::render::InputEventType::MouseDown, .x = 210, .y = 40, .button = 1}));
  CHECK(properties.rowCount() == 5);
  CHECK(properties.handleEvent({.type = glacier::render::InputEventType::KeyRight}));
  CHECK(properties.selectedRow() == 1);
  CHECK(properties.handleEvent({.type = glacier::render::InputEventType::KeyLeft}));
  CHECK(properties.selectedRow() == 0);
  properties.setExpanded(0, false);
  CHECK(properties.rowCount() == 1);
  properties.setExpanded(0, true);
  CHECK(properties.handleWheel(-1, {20, 50}));
  CHECK(properties.firstVisibleRow() == 2 && properties.rowAt({30, 40}) == 2);
  CHECK(properties.handleEvent({.type = glacier::render::InputEventType::MouseDown, .x = 319, .y = 85, .button = 1}));
  CHECK(properties.handleEvent({.type = glacier::render::InputEventType::MouseMove, .x = 350, .y = 5}));
  CHECK(properties.firstVisibleRow() == 0 && properties.selectedRow() == 0);
  CHECK(properties.handleEvent({.type = glacier::render::InputEventType::MouseUp, .x = 350, .y = 5, .button = 1}));
  properties.clear();
  CHECK(properties.selectedRow() == -1 && properties.rowCount() == 0);

  glacier::TableView table;
  table.setHeaders({"Key", "Value"});
  table.setColumnAlignment(0, glacier::Alignment::Trailing);
  table.setColumnAlignment(1, glacier::Alignment::Center);
  table.setColumnAlignment(-1, glacier::Alignment::Center);
  CHECK(table.columnAlignment(0) == glacier::Alignment::Trailing && table.columnAlignment(1) == glacier::Alignment::Center);
  CHECK(table.columnAlignment(-1) == glacier::Alignment::Leading && table.columnAlignment(2) == glacier::Alignment::Leading);
  table.addRow({"Font", "Noto Sans"});
  table.setCellRuns(0, 1, {{"Noto ", {}}, {"Sans", glacier::Color::fromHex(0xabcdef)}});
  CHECK(table.cellText(0, 1) == "Noto Sans");
  table.setSelectedRow(0);
  CHECK(table.rowCount() == 1 && table.selectedRow() == 0);

  table.addRow({"Player Start", "000"}, false);
  table.setSelectedRow(1);
  table.setHoveredRow(1);
  CHECK(table.selectedRow() == 0 && table.hoveredRow() == -1);
  table.setCellText(0, 1, "Noto");
  CHECK(table.cellText(0, 1) == "Noto");
  table.clearRows();
  CHECK(table.selectedRow() == -1 && !table.isRowEnabled(0));

  table.setGeometry({0, 0, 200, 150});
  for (int i = 0; i < 100; ++i) {
    table.addRow({std::to_string(i)});
  }

  CHECK(table.handleScrollBarEvent({.type = glacier::render::InputEventType::MouseMove, .x = 188, .y = 35}));
  CHECK(table.handleScrollBarEvent({.type = glacier::render::InputEventType::MouseDown, .x = 188, .y = 35, .button = 1}));
  CHECK(table.firstVisibleRow() == 0 && table.rowAt({188, 35}) == -1);
  CHECK(table.handleScrollBarEvent({.type = glacier::render::InputEventType::MouseMove, .x = 240, .y = 200}));
  CHECK(table.firstVisibleRow() == 100 - table.visibleRowCount());
  CHECK(table.handleScrollBarEvent({.type = glacier::render::InputEventType::MouseUp, .x = 240, .y = 200, .button = 1}));
  CHECK(!table.handleScrollBarEvent({.type = glacier::render::InputEventType::MouseMove, .x = 240, .y = 20}));
  CHECK(table.firstVisibleRow() == 100 - table.visibleRowCount() && table.selectedRow() == -1);
  table.clearRows();
  CHECK(!table.handleScrollBarEvent({.type = glacier::render::InputEventType::MouseDown, .x = 188, .y = 35, .button = 1}));

  glacier::ListWidget addList;
  addList.setGeometry({0, 0, 160, 44});
  int requests = 0;
  addList.dummyRowActivated.connect([&] {
    ++requests;
  });

  CHECK(!addList.handleClick({20, 10}));
  addList.setDummyRow(glacier::TableView::DummyRowMode::DoubleClick, "Add");
  CHECK(addList.handleClick({20, 10}) && requests == 0);
  CHECK(addList.handleClick({20, 10}, 2) && requests == 1 && addList.count() == 0);
  const auto listIcon = glacier::Image::fromRGBA8(1, 1, std::array<std::uint8_t, 4>{128, 220, 255, 255});
  CHECK(!listIcon.isShared() && listIcon.rgba8().size() == 4 && listIcon.rgba8()[1] == 220);
  addList.addItem("One", listIcon);
  CHECK(listIcon.isShared());
  addList.setCellText(0, 0, "One");
  CHECK(!listIcon.isNull() && addList.cellIcon(0, 0) == listIcon);
  addList.setCellIcon(1, 0, listIcon);
  CHECK(addList.cellIcon(1, 0).isNull() && addList.cellIcon(0, -1).isNull());
  addList.addItem("Two");
  addList.setCurrentRow(0);
  addList.scrollToRow(2);
  CHECK(addList.firstVisibleRow() == 1 && addList.isDummyRow(addList.rowAt({20, 32})));
  addList.setDummyRow(glacier::TableView::DummyRowMode::Click, "Add");
  CHECK(addList.handleClick({20, 32}) && requests == 2 && addList.currentRow() == 0);
  addList.setEnabled(false);
  CHECK(!addList.handleClick({20, 32}) && requests == 2);
  addList.setDummyRow(glacier::TableView::DummyRowMode::Disabled);
  CHECK(addList.firstVisibleRow() == 0 && addList.displayRowCount() == 2);
  glacier::Dialog dlg("Confirm");
  bool accepted = false;
  auto dConn = dlg.accepted.connectScoped([&]() {
    accepted = true;
  });

  dlg.accept();
  CHECK(accepted && dlg.result() == glacier::DialogCode::Accepted);

  // 14. Multi-window & Docking manager
  glacier::dock::WindowManager winMgr(defaultRenderer.device());
  glacier::dock::DockManager dockMgr;
  glacier::Widget central;
  glacier::dock::DockWidget leftDock("Hierarchy");
  glacier::dock::DockWidget rightDock("Inspector");
  glacier::dock::DockWidget bottomDock("Console");
  dockMgr.setCentralWidget(&central);
  dockMgr.addDockWidget(&leftDock, glacier::dock::DockArea::Left);
  dockMgr.addDockWidget(&rightDock, glacier::dock::DockArea::Right);
  dockMgr.addDockWidget(&bottomDock, glacier::dock::DockArea::Bottom);
  dockMgr.layout({0.0f, 0.0f, 1280.0f, 720.0f});
  CHECK(central.geometry().x > 0.0f && central.geometry().width > 0.0f);

  dockMgr.floatDockWidget(&rightDock, {100.0f, 100.0f, 320.0f, 240.0f}, &winMgr);
  CHECK(rightDock.isFloating());
  CHECK(winMgr.windowCount() == 1);
  CHECK(dockMgr.hasNativeFloatingWindow(&rightDock));
  CHECK(dockMgr.floatingWindowFor(&rightDock) != nullptr);

  {
    auto* floating = dockMgr.floatingWindowFor(&rightDock);
    const auto button = rightDock.minimizeButtonRect(rightDock.geometry());
    CHECK(dockMgr.handleEvent({.type = glacier::render::InputEventType::MouseDown, .x = button.x + 8, .y = button.y + 8, .button = 1}, &rightDock));
    CHECK(rightDock.isMinimized() && rightDock.isVisible() && rightDock.isFloating());
    CHECK(!dockMgr.isDockActive(&rightDock));
    CHECK(!dockMgr.renderFloatingWindow(&rightDock, defaultRenderer, glacier::Theme{}, false));
    CHECK(winMgr.windowCount() == 1 && dockMgr.floatingWindowFor(&rightDock) == floating);
    glacier::Settings minimized;
    dockMgr.saveLayout(minimized);
    const auto restore = dockMgr.restoreButtonRect(&rightDock);
    CHECK(restore.width > 0 && restore.y >= dockMgr.restoreStripRect().y);
    CHECK(dockMgr.handleEvent({.type = glacier::render::InputEventType::MouseDown, .x = restore.x + 8, .y = restore.y + 8, .button = 1}));
    CHECK(!rightDock.isMinimized() && dockMgr.floatingWindowFor(&rightDock) == floating);
    CHECK(dockMgr.restoreStripRect().height == 0);
    dockMgr.restoreLayout(minimized);
    CHECK(rightDock.isMinimized());
    CHECK(dockMgr.activateDockWidget(&rightDock));
    CHECK(!rightDock.isMinimized());
  }

  {
    glacier::dock::DockManager manager;
    glacier::dock::DockWidget a("First");
    glacier::dock::DockWidget b("Second");
    glacier::Widget editor;
    manager.setCentralWidget(&editor);
    manager.addDockWidget(&a, glacier::dock::DockArea::Left);
    manager.addDockWidget(&b, glacier::dock::DockArea::Right);
    const glacier::Rect workspace{10, 20, 245, 400};
    manager.layout(workspace);
    CHECK(!manager.setDockMinimized(&a, true));
    const glacier::Rect original{30, 50, 190, 135};
    manager.floatDockWidget(&a, original);
    manager.floatDockWidget(&b, {40, 60, 175, 140});
    CHECK(manager.setDockMinimized(&a, true));
    CHECK(manager.setDockMinimized(&b, true));
    CHECK(manager.restoreButtonRect(&a).bottom() < manager.restoreButtonRect(&b).y);
    CHECK(editor.geometry().bottom() == manager.restoreStripRect().y);
    b.setVisible(false);
    manager.layout(workspace);
    CHECK(manager.restoreButtonRect(&b).width == 0);
    CHECK(manager.setDockMinimized(&a, false));
    CHECK(a.floatingBounds() == original && editor.geometry() == workspace);
    b.setVisible(true);
    manager.redockWidget(&b, glacier::dock::DockArea::Right);
    CHECK(!b.isMinimized() && manager.restoreStripRect().height == 0);
  }

  glacier::Settings dockSettings;
  dockMgr.saveLayout(dockSettings);
  dockMgr.redockWidget(&rightDock, glacier::dock::DockArea::Left);
  CHECK(winMgr.windowCount() == 0);
  dockMgr.restoreLayout(dockSettings);
  CHECK(rightDock.isFloating());
  CHECK(winMgr.windowCount() == 1);

  {
    using enum glacier::render::InputEventType;
    glacier::dock::DockManager manager;
    glacier::dock::DockWidget a("Alpha");
    glacier::dock::DockWidget b("Beta");
    glacier::dock::DockWidget c("Gamma");
    glacier::dock::DockWidget d("Delta");
    glacier::Widget editor;
    manager.setCentralWidget(&editor);
    manager.addDockWidget(&a, glacier::dock::DockArea::Left);
    manager.addDockWidget(&b, glacier::dock::DockArea::Right);
    manager.layout({10, 50, 1000, 600});
    const auto mouse = [&](glacier::render::InputEventType type, glacier::Vec2 point) {
      return manager.handleEvent({.type = type, .x = point.x, .y = point.y, .button = 1});
    };

    CHECK(mouse(MouseDown, {40, 60}));
    CHECK(mouse(MouseMove, {1000, 300}));
    CHECK(manager.isDragging());
    const auto preview = manager.dropPreview();
    CHECK(preview.width > 0 && preview.y > b.geometry().y);
    CHECK(mouse(MouseUp, {1000, 300}));
    CHECK(a.area() == glacier::dock::DockArea::Right && a.geometry() == preview);
    CHECK(manager.splitDockWidget(&b, &c, glacier::dock::DockArea::Left));
    CHECK(c.geometry().right() < b.geometry().x);
    CHECK(manager.tabifyDockWidget(&c, &d));
    CHECK(manager.isDockActive(&d) && !manager.isDockActive(&c));
    const auto box = c.geometry();
    CHECK(mouse(MouseDown, {box.x + 8, box.y + 10}));
    CHECK(mouse(MouseUp, {box.x + 8, box.y + 10}));
    CHECK(manager.isDockActive(&c));
    CHECK(mouse(MouseDown, {box.right() + 2, box.y + 40}));
    CHECK(mouse(MouseUp, {box.right() + 25, box.y + 40}));
    CHECK(glacier::util::abs(c.geometry().width - box.width - 23.f) < .01f);
    const auto resized = c.geometry();
    glacier::Settings state;
    manager.saveLayout(state);
    manager.redockWidget(&c, glacier::dock::DockArea::Bottom);
    manager.restoreLayout(state);
    CHECK(glacier::util::abs(c.geometry().width - resized.width) < 0.01f && manager.isDockActive(&c));
    CHECK(!manager.isDockActive(&d));
    c.setAllowedAreas(glacier::dock::DockArea::Right);
    manager.floatDockWidget(&c, {0, 0, 200, 200});
    CHECK(!c.isFloating());
    CHECK(mouse(MouseDown, {box.x + 8, box.y + 10}));
    CHECK(mouse(MouseMove, {11, 300}));
    CHECK(manager.dropPreview().width == 0);
    CHECK(manager.handleEvent({.type = KeyEscape}));
    CHECK(c.area() == glacier::dock::DockArea::Right && !manager.isDragging());
    {
      glacier::dock::WindowManager temporary(defaultRenderer.device());
      manager.setWindowManager(&temporary);
      manager.floatDockWidget(&a, {0, 0, 300, 240});
      CHECK(manager.floatingWindowCount() == 1);
    }

    CHECK(manager.windowManager() == nullptr && !a.isFloating());
    {
      glacier::dock::DockWidget transient("Transient");
      manager.addDockWidget(&transient, glacier::dock::DockArea::Center);
      CHECK(transient.geometry().bottom() <= editor.geometry().y);
    }

    CHECK(manager.dockCount() == 4);
    manager.removeDockWidget(&d);
    CHECK(manager.dockCount() == 3);
  }

  // 15. Qt SizePolicy API, button content autosizing, and layout-to-window fitting
  glacier::SizePolicy sp(glacier::SizePolicy::Expanding, glacier::SizePolicy::Fixed, glacier::SizePolicy::ControlType::PushButton);
  sp.setHorizontalStretch(3);
  sp.setRetainSizeWhenHidden(true);
  CHECK(sp.horizontalPolicy() == glacier::SizePolicy::Expanding);
  CHECK(sp.verticalPolicy() == glacier::SizePolicy::Fixed);
  CHECK(sp.horizontalStretch() == 3);
  CHECK(sp.retainSizeWhenHidden());
  CHECK(sp.wantsToExpand(glacier::Orientation::Horizontal));
  CHECK(!sp.canGrow(glacier::Orientation::Vertical));
  CHECK(sp.expandingDirections() == glacier::SizePolicy::skHorizontalDirection);
  const glacier::SizePolicy transposed = sp.transposed();
  CHECK(transposed.horizontalPolicy() == glacier::SizePolicy::Fixed);
  CHECK(transposed.verticalPolicy() == glacier::SizePolicy::Expanding);

  glacier::Window policyWin("Policy Demo", {0.0f, 0.0f, 520.0f, 120.0f});
  auto* hbox = policyWin.setLayout<glacier::HBoxLayout>();
  hbox->setMargins(glacier::Margins::uniform(10.0f));
  hbox->setSpacing(8.0f);

  auto* longBtn = policyWin.emplaceChild<glacier::PushButton>("Save Project Configuration");
  auto* expandBtn = policyWin.emplaceChild<glacier::PushButton>("OK");
  expandBtn->setSizePolicy(glacier::SizePolicy::Expanding, glacier::SizePolicy::Fixed);
  hbox->addWidget(longBtn);
  hbox->addWidget(expandBtn);

  policyWin.setGeometry({0.0f, 0.0f, 520.0f, 120.0f});
  CHECK(longBtn->geometry().width >= glacier::measureDefaultText("Save Project Configuration").width + 20.0f);
  CHECK(std::fabs(longBtn->geometry().height - 28.0f) < 0.01f);     // Fixed height respected
  CHECK(expandBtn->geometry().width > expandBtn->sizeHint().width); // Expanding absorbs extra width
  CHECK(policyWin.contentsRect().y == glacier::Window::skTitleBarHeight);
  CHECK(policyWin.sizeHint().height >= hbox->sizeHint().height + glacier::Window::skTitleBarHeight);

  auto& manager = glacier::FontManager::current();
  const auto regular = manager.defaultFont();
  auto bold = regular;
  bold.weight = glacier::FontWeight::Bold;
  const auto initialWidth = longBtn->geometry().width;
  CHECK(manager.setDefaultFont(bold));
  CHECK(hbox->isDirty());
  policyWin.updateLayout();
  CHECK(!hbox->isDirty());
  CHECK(longBtn->geometry().width == longBtn->sizeHint().width);
  CHECK(longBtn->geometry().width != initialWidth);
  CHECK(expandBtn->geometry().x >= longBtn->geometry().right());
  CHECK(manager.setDefaultFont(bold));
  CHECK(!hbox->isDirty());
  CHECK(manager.setDefaultFont(regular));
  policyWin.updateLayout();
  CHECK(longBtn->geometry().width == initialWidth);

  longBtn->setText("Save");
  CHECK(hbox->isDirty());
  hbox->activate();
  CHECK(!hbox->isDirty());
  CHECK(longBtn->geometry().width < glacier::measureDefaultText("Save Project Configuration").width);

  // 16. Application identity, device name propagation & SettingsManager config paths
  {
    glacier::Application app("FrostStudio", "ArcticLabs", "0.5.0");
    CHECK(glacier::Application::instance() == &app);
    CHECK(app.deviceName() == "ArcticLabs - FrostStudio");

    glacier::render::Renderer appRenderer({.backend = cfg.backend});
    CHECK(appRenderer.device().deviceName() == "ArcticLabs - FrostStudio");

    const auto winDir = glacier::SettingsManager::resolveConfigDirectory(glacier::ConfigPlatform::Windows, "FrostStudio", "ArcticLabs", [](std::string_view key) -> std::string {
      if (key == "APPDATA") {
        return "C:/Users/Dev/AppData/Roaming";
      }

      return {};
    });

    CHECK(winDir.generic_string() == "C:/Users/Dev/AppData/Roaming/ArcticLabs/FrostStudio");

    const auto macDir = glacier::SettingsManager::resolveConfigDirectory(glacier::ConfigPlatform::MacOS, "FrostStudio", "ArcticLabs", [](std::string_view key) -> std::string {
      if (key == "HOME") {
        return "/Users/dev";
      }

      return {};
    });

    CHECK(macDir.generic_string() == "/Users/dev/Library/Application Support/ArcticLabs/FrostStudio");

    const auto xdgDir = glacier::SettingsManager::resolveConfigDirectory(glacier::ConfigPlatform::Linux, "FrostStudio", "ArcticLabs", [](std::string_view key) -> std::string {
      if (key == "XDG_CONFIG_HOME") {
        return "/home/dev/.custom_config";
      }

      return {};
    });

    CHECK(xdgDir.generic_string() == "/home/dev/.custom_config/ArcticLabs/FrostStudio");

    const auto linuxFallback = glacier::SettingsManager::resolveConfigDirectory(glacier::ConfigPlatform::Linux, "FrostStudio", "ArcticLabs", [](std::string_view key) -> std::string {
      if (key == "HOME") {
        return "/home/dev";
      }

      return {};
    });

    CHECK(linuxFallback.generic_string() == "/home/dev/.config/ArcticLabs/FrostStudio");

    glacier::SettingsManager mgr("test_settings.ini");
    const auto tempDir = std::filesystem::temp_directory_path() / "glacierui_settings_test";
    mgr.setConfigDirectory(tempDir);
    mgr.settings().setValue("window.width", "1440");
    CHECK(mgr.save());

    glacier::SettingsManager reloaded("test_settings.ini");
    reloaded.setConfigDirectory(tempDir);
    CHECK(reloaded.load());
    CHECK(reloaded.settings().value("window.width") == "1440");
    std::error_code ec;
    std::filesystem::remove_all(tempDir, ec);
  }

  CHECK(glacier::Application::instance() == nullptr);

  // 17. MenuBar accelerator parsing & dropdown dispatch
  {
    glacier::MenuBar mb;
    mb.setGeometry({0.0f, 0.0f, 640.0f, 26.0f});
    glacier::Menu* fm = mb.addMenu("&File");
    glacier::Action saveItem("&Save");
    saveItem.setShortcut("Ctrl+S");
    bool saved = false;
    auto sConn = saveItem.triggered.connectScoped([&](bool) {
      saved = true;
    });

    fm->addAction(&saveItem);
    CHECK(fm->displayTitle() == "File");
    CHECK(fm->acceleratorKey() == 'f');
    CHECK(fm->underlineIndex() == 0);
    CHECK(mb.handleAccelerator('f'));
    CHECK(mb.openMenuIndex() == 0);
    CHECK(mb.handleAccelerator('s'));
    CHECK(saved && mb.openMenuIndex() == -1);
  }

  // 18. Widget interaction states and automatic text contrast
  {
    glacier::PushButton stateBtn("Go");
    CHECK(stateBtn.interactionState() == glacier::WidgetState::Idle);
    stateBtn.setHovered(true);
    CHECK(stateBtn.interactionState() == glacier::WidgetState::Hover);
    stateBtn.setPressed(true);
    CHECK(stateBtn.interactionState() == glacier::WidgetState::Active);
    stateBtn.setEnabled(false);
    CHECK(stateBtn.interactionState() == glacier::WidgetState::Disabled);

    const glacier::Color lightText = glacier::Color::fromHex(0xEAF4FB, 1.0f);
    const glacier::Color lightBg = glacier::Color::fromHex(0xF8FCFF, 1.0f);
    const glacier::Color fixedDark = glacier::render::Renderer::ensureReadableText(lightText, lightBg);
    CHECK(fixedDark.r < 0.2f && fixedDark.g < 0.2f && fixedDark.b < 0.25f);

    const glacier::Color darkText = glacier::Color::fromHex(0x102130, 1.0f);
    const glacier::Color darkBg = glacier::Color::fromHex(0x0E1621, 1.0f);
    const glacier::Color fixedLight = glacier::render::Renderer::ensureReadableText(darkText, darkBg);
    CHECK(fixedLight.r > 0.9f && fixedLight.g > 0.9f && fixedLight.b > 0.9f);
  }

  // 19. HarfBuzz-ready TextShaper (Farsi RTL, Japanese CJK, Latin)
  {
    glacier::TextShaper shaper;
    const glacier::ShapedRun farsi = shaper.shape("سلام گلیشیر", 15.0f);
    CHECK(farsi.direction == glacier::TextDirection::RightToLeft);
    CHECK(farsi.script == glacier::TextScript::Arabic);
    CHECK(farsi.glyphs.size() > 0 && farsi.totalAdvance > 0.0f);

    const glacier::ShapedRun jp = shaper.shape("こんにちは氷河UI", 15.0f);
    CHECK(jp.direction == glacier::TextDirection::LeftToRight);
    CHECK(jp.script == glacier::TextScript::Japanese);
    CHECK(jp.glyphs.size() > 0 && jp.totalAdvance > 0.0f);

    const glacier::ShapedRun en = shaper.shape("GlacierUI", 15.0f);
    CHECK(en.direction == glacier::TextDirection::LeftToRight);
    CHECK(en.script == glacier::TextScript::Latin);
    CHECK(en.glyphs.size() == 9);
  }

#if defined(__linux__) && !defined(__ANDROID__)
  // Isolate the Plasma fallback from the user's session bus and configuration.
  {
    namespace fs = std::filesystem;
    std::error_code ec;
    const auto root = fs::temp_directory_path(ec) / ("glacier-plasma-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    CHECK(!ec && fs::create_directory(root, ec));
    CHECK(fs::create_directory(root / ".config", ec));
    CHECK(bool(std::ofstream(root / ".config/kdeglobals") << "[Colors:Window]\nBackgroundNormal=231,232,233\n"));
    CHECK(bool(std::ofstream(root / "kdeglobals") << "[Colors:Window]\nBackgroundNormal = 14, 25, 36\r\nForegroundNormal=244,245,246\nForegroundInactive=255,255,255,127\n"
                                                     "BackgroundAlternate=10,20,30\nForegroundPositive=11,22,44\nForegroundNeutral=22,33,55\nForegroundNegative=33,44,66\n"
                                                     "[Colors:View]\nBackgroundNormal=4,5,6\nBackgroundAlternate=7,8,9\nForegroundNormal=88,99,111\n"
                                                     "[Colors:Button]\nBackgroundNormal=700,1,2\nForegroundNormal=250,251,252\nBackgroundAlternate=10,11,12\n"
                                                     "DecorationHover=50,60,70\nDecorationFocus=60,70,80\n"
                                                     "[Colors:Selection]\nBackgroundNormal=102,119,136\nForegroundNormal=11,22,33\nDecorationHover=10,30,50\n"
                                                     "[Colors:Header]\nBackgroundNormal=111,112,113\nForegroundNormal=220,221,222\n"
                                                     "[WM]\nactiveFrame=20,30,40\nactiveBackground=80,90,100\nactiveForeground=200,201,202\n"));
    CHECK(fs::create_directory(root / "gtk-3.0", ec));
    CHECK(bool(std::ofstream(root / "gtk-3.0/colors.css") << "@define-color borders_breeze #abc123;\n"));

    struct SavedVariable {
      const char* key;
      std::optional<std::string> value;

      explicit SavedVariable(const char* name)
      : key(name) {
        if (const auto* original = std::getenv(name)) {
          value = original;
        }
      }

      ~SavedVariable() {
        if (value) {
          setenv(key, value->c_str(), 1);
        } else {
          unsetenv(key);
        }
      }
    };

    const SavedVariable bus("DBUS_SESSION_BUS_ADDRESS");
    const SavedVariable desktop("XDG_CURRENT_DESKTOP");
    const SavedVariable homeDir("HOME");
    const SavedVariable config("XDG_CONFIG_HOME");
    CHECK(unsetenv("DBUS_SESSION_BUS_ADDRESS") == 0);
    CHECK(setenv("XDG_CURRENT_DESKTOP", "KDE", 1) == 0);
    CHECK(setenv("HOME", root.c_str(), 1) == 0);
    CHECK(setenv("XDG_CONFIG_HOME", root.c_str(), 1) == 0);
    const auto palette = glacier::Theme::system().palette;
    CHECK(palette.windowBg == glacier::Color::fromHex(0x0e1924));
    CHECK(palette.textPrimary == glacier::Color::fromHex(0xf4f5f6));
    CHECK(palette.textDisabled == glacier::Color::fromHex(0xffffff, 127.f / 255.f));
    CHECK(palette.base == glacier::Color::fromHex(0x040506));
    CHECK(palette.surface == glacier::Theme::dark().palette.surface);
    CHECK(palette.accent == glacier::Color::fromHex(0x667788));
    CHECK(palette.accentText == glacier::Color::fromHex(0x0b1621));
    CHECK(palette.accentHover == glacier::Color::fromHex(0x0a1e32));
    CHECK(palette.textSecondary == palette.textDisabled);
    CHECK(palette.buttonText == glacier::Color::fromHex(0xfafbfc));
    CHECK(palette.viewText == glacier::Color::fromHex(0x58636f));
    CHECK(palette.alternateBase == glacier::Color::fromHex(0x070809));
    CHECK(palette.border == glacier::Color::fromHex(0x141e28));
    CHECK(palette.hoverBorder == glacier::Color::fromHex(0x323c46));
    CHECK(palette.focusBorder == glacier::Color::fromHex(0x3c4650));
    CHECK(palette.surfaceHover == glacier::util::colorLerp(palette.surface, glacier::Color::fromHex(0x323c46), .18f));
    CHECK(palette.surfaceActive == glacier::Color::fromHex(0x0a0b0c));
    CHECK(palette.titleBar == glacier::Color::fromHex(0x6f7071));
    CHECK(palette.titleText == glacier::Color::fromHex(0xdcddde));
    CHECK(palette.success == glacier::Color::fromHex(0x0b162c));
    CHECK(palette.warning == glacier::Color::fromHex(0x162137));
    CHECK(palette.danger == glacier::Color::fromHex(0x212c42));
    CHECK(bool(std::ofstream(root / "kdeglobals") << "[Colors:Window]\nBackgroundAlternate=10,20,30\n[WM]\nactiveBackground=80,90,100\nactiveForeground=200,201,202\n"));
    const auto exported = glacier::Theme::system().palette;
    CHECK(exported.border == glacier::Color::fromHex(0xabc123));
    CHECK(exported.titleBar == glacier::Color::fromHex(0x505a64));
    CHECK(exported.titleText == glacier::Color::fromHex(0xc8c9ca));
    CHECK(bool(std::ofstream(root / "gtk-3.0/colors.css") << "@define-color borders_breeze #12nope;\n"));
    CHECK(glacier::Theme::system().palette.border == glacier::Color::fromHex(0x0a141e));
    CHECK(unsetenv("XDG_CONFIG_HOME") == 0);
    const auto home = glacier::Theme::system().palette;
    CHECK(home.windowBg == glacier::Color::fromHex(0xe7e8e9));
    CHECK(home.textPrimary == glacier::Theme::light().palette.textPrimary);
    CHECK(fs::remove_all(root, ec) > 0 && !ec);
  }
#endif

  std::cout << "All GlacierUI core, app, settings, font, Qt, sizing policy, docking, multi-window & Hi-DPI tests passed.\n";
  return 0;
}
