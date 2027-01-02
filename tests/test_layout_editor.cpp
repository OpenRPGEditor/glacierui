#include "glacier/core/DiagnosticBag.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/containers/LayoutDefinition.hpp"
#include "glacier/widgets/containers/LayoutEditor.hpp"
#include "glacier/widgets/containers/LayoutProperties.hpp"
#include "glacier/widgets/containers/TabWidget.hpp"
#include "glacier/widgets/containers/WidgetFactory.hpp"
#include "glacier/widgets/containers/WidgetType.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/display/Label.hpp"
#include "glacier/widgets/input/Dial.hpp"
#include "glacier/widgets/input/ScriptEditor.hpp"
#include "widgets/containers/ConnectionPath.hpp"

#if GLACIER_WITH_SDL3
#include "render/platform/sdl/SdlKeysPriv.hpp"
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_keycode.h>
#endif

#include <cassert>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace {
class LevelToggle final : public glacier::CheckBox {
public:
  static inline int previews{};

  static std::unique_ptr<glacier::CheckBox> createDesignerPreview() {
    if (!glacier::WidgetFactory::isDesignerPreview()) {
      return {};
    }

    ++previews;
    auto preview = std::make_unique<glacier::CheckBox>();
    preview->setChecked(true);
    return preview;
  }

  LevelToggle() {
    assert(glacier::WidgetFactory::isDesignerPreview());
  }

  static constexpr glacier::WidgetType skDesignerType{.name = "LevelToggle", .category = "Game", .baseClass = "CheckBox", .customRendering = true};
};

bool disconnectCurve() {
  using enum glacier::render::InputEventType;
  glacier::LayoutEditor editor;
  editor.setToolBarVisible(false);
  editor.setPaletteVisible(false);
  editor.setGeometry({.width = 900, .height = 540});
  editor.setConnectionMode(true);
  const std::string source = R"({"children":[
    {"type":"CheckBox","id":"a","x":24,"y":32,"width":100,"height":32},
    {"type":"CheckBox","id":"b","x":600,"y":340,"width":100,"height":32}],
    "connections":[["a","toggled","b","setChecked"]]})";
  if (!editor.setSource(source)) {
    return false;
  }

  glacier::render::RendererConfig config;
  config.backend = glacier::render::BackendType::Null;
  glacier::render::Renderer renderer(config);
  const auto theme = glacier::Theme::glacier();
  const auto paint = [&] {
    renderer.beginFrame(theme);
    editor.render(renderer, theme);
    renderer.endFrame(false);
  };

  paint();
  const auto& preview = editor.preview();
  const auto path = glacier::detail::connectionPath(preview.widget("a")->geometry(), preview.widget("b")->geometry(), preview.geometry(), 0, 1);
  // The cubic at t=1/4 sits outside the label and well off the straight chord.
  const auto point = glacier::util::div(glacier::util::mul(path.start, 27.F) + glacier::util::mul(path.first, 27.F) + glacier::util::mul(path.second, 9.F) + path.end, 64.F);
  const auto click = [&](glacier::Vec2 position, int button) {
    return editor.handleEvent({.type = MouseDown, .x = position.x, .y = position.y, .button = button}) && editor.handleEvent({.type = MouseUp, .x = position.x, .y = position.y, .button = button});
  };

  click(path.start + glacier::util::mul(path.end - path.start, .25F), 3);
  if (editor.source() != source || !click(point, 1) || editor.canUndo() || !editor.handleEvent({.type = KeyDelete}) || !preview.connections().empty() || editor.source().contains("connections") ||
      !editor.undo() || editor.source() != source) {
    return false;
  }

  paint();
  return click(point, 3) && preview.connections().empty() && editor.undo() && editor.source() == source && editor.redo() && preview.connections().empty();
}

bool containerDrag(std::string_view declaration, std::string_view retained) {
  using enum glacier::render::InputEventType;
  glacier::LayoutEditor designer;
  designer.setGeometry({.width = 1100, .height = 620});
  designer.setDesignMode(true);
  designer.setSnapToGrid(false);
  const auto source = std::string("{") + std::string(declaration) +
                      R"(,"children":[{"type":"PushButton","id":"first","text":"First","width":164,"height":36},{"type":"PushButton","id":"second","text":"Second","width":164,"height":36}]})";
  if (!designer.setSource(source)) {
    return false;
  }

  const auto& preview = designer.preview();
  const auto first = preview.childAt(0)->geometry();
  const auto second = preview.childAt(1)->geometry();
  const auto start = glacier::util::rectCenter(first);
  const glacier::Vec2 delta{.x = 12, .y = 72};
  const auto end = start + delta;
  if (!designer.handleEvent({.type = MouseDown, .x = start.x, .y = start.y, .button = 1}) || !designer.handleEvent({.type = MouseMove, .x = end.x, .y = end.y, .leftButtonHeld = true}) ||
      !designer.handleEvent({.type = MouseUp, .x = end.x, .y = end.y, .button = 1})) {
    return false;
  }

  const auto placed = [&] {
    return designer.isValid() && preview.isCanvas() && designer.source().contains(retained) && preview.childAt(0)->geometry().pos() == first.pos() + delta && preview.childAt(1)->geometry() == second;
  };

  return placed() && designer.undo() && designer.source() == source && !preview.isCanvas() && designer.redo() && placed();
}

bool nestedDrag() {
  using enum glacier::render::InputEventType;
  glacier::LayoutEditor designer;
  designer.setGeometry({.width = 1100, .height = 620});
  designer.setDesignMode(true);
  designer.setSnapToGrid(false);
  if (!designer.setSource(R"({"children":[{"type":"HeaderedGroupBox","id":"group","text":"Conditions","checked":true,"height":340,"width":650,"children":[
    {"type":"PushButton","id":"first","text":"First","width":164,"height":36},
    {"type":"Label","id":"second","text":"Second","buddy":"first","width":164,"height":36}]}],"connections":[["first","clicked","second","setText"]]})")) {
    return false;
  }

  const auto& preview = designer.preview();
  const auto first = preview.widget("first")->geometry();
  const auto sibling = preview.widget("second")->geometry();
  const auto group = preview.widget("group")->geometry();
  const auto start = glacier::util::rectCenter(first);
  const glacier::Vec2 delta{.x = 16, .y = 108};
  const auto end = start + delta;
  if (!designer.handleEvent({.type = MouseDown, .x = start.x, .y = start.y, .button = 1}) || !designer.handleEvent({.type = MouseMove, .x = end.x, .y = end.y, .leftButtonHeld = true}) ||
      !designer.handleEvent({.type = MouseUp, .x = end.x, .y = end.y, .button = 1}) || !designer.handleEvent({.type = KeyRight})) {
    return false;
  }

  const auto unchanged = [&] {
    return designer.isValid() && preview.widget("group") != nullptr && preview.widget("group")->geometry() == group && preview.widget("second") != nullptr &&
           preview.widget("second")->geometry() == sibling;
  };

  if (!unchanged() || preview.widget("first") == nullptr || preview.widget("first")->geometry().pos() != first.pos() + delta + glacier::Vec2{.x = 1}) {
    return false;
  }

  const std::string moved(designer.source());
  return designer.handleEvent({.type = KeyDelete}) && unchanged() && preview.widget("first") == nullptr && !designer.source().contains("buddy") && !designer.source().contains("connections") &&
         designer.undo() && designer.source() == moved && designer.redo() && unchanged() && preview.widget("first") == nullptr;
}

bool constrainedDrag(bool snap) {
  using enum glacier::render::InputEventType;
  glacier::LayoutEditor designer;
  designer.setGeometry({.width = 1100, .height = 620});
  designer.setDesignMode(true);
  designer.setSnapToGrid(snap);
  const std::string source = R"({"type":"HBox","children":[
    {"stretch":1,"padding":0,"spacing":3,"children":[{"text":"Name","height":20},{"type":"LineEdit","id":"name","stretch":1}]},
    {"stretch":1,"padding":0,"spacing":3,"children":[{"text":"Nickname","height":20},{"type":"LineEdit","id":"nickname","stretch":1}]}]})";
  if (!designer.setSource(source)) {
    return false;
  }

  const auto& preview = designer.preview();
  const auto first = preview.widget("name")->geometry();
  const auto sibling = preview.widget("nickname")->geometry();
  const auto start = glacier::util::rectCenter(first);
  const auto unchanged = [&] {
    return designer.source() == source && preview.widget("name")->geometry() == first && preview.widget("nickname")->geometry() == sibling;
  };

  return designer.handleEvent({.type = MouseDown, .x = start.x, .y = start.y, .button = 1}) && designer.handleEvent({.type = MouseMove, .x = start.x - 12, .y = start.y, .leftButtonHeld = true}) &&
         designer.handleEvent({.type = MouseUp, .x = start.x - 12, .y = start.y, .button = 1}) && unchanged() && designer.handleEvent({.type = KeyLeft}) && unchanged() &&
         designer.handleEvent({.type = KeyDelete}) && designer.undo() && unchanged();
}

bool designPage(std::string_view identity) {
  using enum glacier::render::InputEventType;
  glacier::LayoutEditor designer;
  designer.setGeometry({.width = 1100, .height = 620});
  designer.setDesignMode(true);
  const auto source = std::string(R"([{"type":"TabWidget",)") + std::string(identity) +
                      R"("height":32,"properties":{"pages":{"basic":"Basic","params":"Parameters"},"closable":true,"addButton":true,"movable":true}},
    {"id":"basic","text":"Basic"},{"id":"params","children":[{"type":"LineEdit","id":"hp"},{"type":"LineEdit","id":"mp"}]}])";
  if (!designer.setSource(source)) {
    return false;
  }

  const auto& preview = designer.preview();
  const auto click = [&](glacier::Rect bounds) {
    const auto point = glacier::util::rectCenter(bounds);
    return designer.handleEvent({.type = MouseDown, .x = point.x, .y = point.y, .button = 1}) && designer.handleEvent({.type = MouseUp, .x = point.x, .y = point.y, .button = 1});
  };

  const auto active = [&] {
    return designer.isValid() && preview.widget("params") != nullptr && preview.widget("params")->isVisible() && !preview.widget("basic")->isVisible();
  };

  const auto* tabs = dynamic_cast<const glacier::TabWidget*>(preview.childAt(0));
  if (tabs == nullptr || !click(tabs->tabRect(1)) || !active() || designer.canUndo() || designer.source() != source) {
    return false;
  }

  return preview.widget("hp") != nullptr && click(preview.widget("hp")->geometry()) && designer.handleEvent({.type = KeyDelete}) && active() && preview.widget("hp") == nullptr && designer.undo() &&
         active() && designer.selectedPath() == std::vector<size_t>{2, 0} && designer.source() == source && designer.redo() && active() && designer.setSource(source) && !active();
}

bool deleteTabTarget() {
  using enum glacier::render::InputEventType;
  glacier::LayoutEditor designer;
  designer.setGeometry({.width = 1100, .height = 620});
  designer.setDesignMode(true);
  const auto& preview = designer.preview();
  const auto remove = [&](std::string_view id) {
    const auto* target = preview.widget(id);
    if (target == nullptr) {
      return false;
    }

    const auto point = glacier::util::rectCenter(target->geometry());
    const std::string before(designer.source());
    return designer.handleEvent({.type = MouseDown, .x = point.x, .y = point.y, .button = 1}) && designer.handleEvent({.type = MouseUp, .x = point.x, .y = point.y, .button = 1}) &&
           designer.handleEvent({.type = KeyDelete}) && designer.isValid() && preview.widget(id) == nullptr && designer.undo() && designer.source() == before && designer.redo() &&
           designer.isValid() && preview.widget(id) == nullptr;
  };

  if (!designer.setSource(R"([{"type":"TabWidget","height":32,"properties":{"tabs":{"amount":"Amount","state":"State"},"visibleOn":{"amount":["amount"],"slider":["amount","state"]}}},
    {"children":[{"id":"amount","text":"Amount"},{"type":"Slider","id":"slider"}]}])") ||
      !remove("amount") || !designer.source().contains("Amount") || !designer.source().contains("visibleOn")) {
    return false;
  }

  return designer.setSource(R"([{"type":"TabWidget","height":32,"properties":{"pages":{"first":"First","second":"Second"},"visibleOn":{"shared":["first","second"],"single":["first"]}}},
    {"id":"first","text":"Page one"},{"id":"second","text":"Page two"},{"id":"shared","text":"Shared"},{"id":"single","text":"Single"}])") &&
         remove("first") && designer.source().contains("visibleOn") && preview.widget("shared") != nullptr && remove("second") && !designer.source().contains("visibleOn") &&
         !designer.source().contains("pages") && preview.widget("single") != nullptr;
}
} // namespace

int main() {
  if (!disconnectCurve()) {
    return 1;
  }

  using enum glacier::render::InputEventType;

  if (!containerDrag(R"("type":"Grid","columns":2)", "first") || !containerDrag(R"("type":"HeaderedGroupBox","text":"Conditions","checked":true)", "HeaderedGroupBox") || !nestedDrag() ||
      !constrainedDrag(true) || !constrainedDrag(false)) {
    return 1;
  }

  if (!designPage("") || !designPage(R"("id":"tabs",)") || !deleteTabTarget()) {
    return 1;
  }

  {
    constexpr glacier::Rect canvas{0, 0, 800, 600};
    constexpr glacier::Rect dial{48, 76, 80, 80};
    constexpr glacier::Rect spin{462, 100, 124, 32};
    const auto forward = glacier::detail::connectionPath(dial, spin, canvas, 0, 2);
    const auto back = glacier::detail::connectionPath(spin, dial, canvas, 1, 2);
    assert(forward.end.y < back.start.y && forward.start.y < back.end.y);
    assert(forward.midpoint().y + 24 < back.midpoint().y);
    assert(forward.arrowBack.x == -1 && back.arrowBack.x == 1);
    const auto single = glacier::detail::connectionPath(dial, spin, canvas, 0, 1);
    assert(single.start.y == 116 && single.end.y == 116);
    constexpr glacier::Rect adjacent{136, 100, 124, 32};
    const auto above = glacier::detail::connectionPath(dial, adjacent, canvas, 0, 2);
    const auto below = glacier::detail::connectionPath(adjacent, dial, canvas, 1, 2);
    assert(above.midpoint().y < dial.y && below.midpoint().y > dial.bottom());
    constexpr glacier::Rect edge{0, 76, 800, 524};
    const auto inner = glacier::detail::connectionPath(dial, adjacent, edge, 0, 2);
    const auto outer = glacier::detail::connectionPath(adjacent, dial, edge, 1, 2);
    assert(inner.start.x > outer.end.x && inner.end.x < outer.start.x);
    assert(inner.midpoint().y > dial.bottom() && inner.midpoint().y < outer.midpoint().y);
    constexpr glacier::Rect stacked{32, 256, 124, 32};
    for (size_t lane = 0; lane < 3; ++lane) {
      const auto parallel = glacier::detail::connectionPath(dial, stacked, canvas, lane, 3);
      assert(parallel.midpoint().x == 91 + (float(lane) - 1) * 32);
    }
  }

#if GLACIER_WITH_SDL3
#ifdef __APPLE__
  constexpr auto command = SDL_KMOD_LGUI;
#else
  constexpr auto command = SDL_KMOD_LCTRL;
#endif
  const auto decode = [](SDL_Keycode key, SDL_Keymod modifiers, bool repeat = false) {
    SDL_KeyboardEvent input{};
    input.key = key;
    input.mod = modifiers;
    input.repeat = repeat;
    glacier::render::InputEvent result;
    if (!glacier::render::sdl::decodeKeyDown(input, result)) {
      return std::optional<glacier::render::InputEvent>{};
    }

    return std::optional{result};
  };

  for (auto key : {SDLK_Z, SDLK_P, SDLK_I, SDLK_E, SDLK_0, SDLK_9}) {
    const auto input = decode(key, SDL_KMOD_NONE);
    assert(input && input->type == KeyCharacter);
    assert(input->text.size() == 1 && input->text.front() == (key >= SDLK_A ? 'A' + key - SDLK_A : key));
    assert(!decode(key, SDL_KMOD_NONE, true));
    assert(!decode(key, SDL_KMOD_LSHIFT));
    assert(!decode(key, SDL_KMOD_LALT));
  }

  assert(!decode(SDLK_Y, SDL_KMOD_LSHIFT));
  assert(!decode(SDLK_Z, command | SDL_KMOD_RALT));
  for (auto [key, type] : {std::pair{SDLK_A, KeySelectAll}, std::pair{SDLK_C, KeyCopy}, std::pair{SDLK_X, KeyCut}, std::pair{SDLK_V, KeyPaste}, std::pair{SDLK_O, KeyOpen}, std::pair{SDLK_N, KeyNew},
                           std::pair{SDLK_F, KeyFind}}) {
    const auto shortcut = decode(key, command);
    assert(shortcut && shortcut->type == type && shortcut->control);
    assert(decode(key, SDL_KMOD_NONE)->type == KeyCharacter);
    assert(!decode(key, command | SDL_KMOD_RALT));
    assert(!decode(key, command | SDL_KMOD_LSHIFT));
  }

  assert(!decode(SDLK_A, command, true));
#ifdef __APPLE__
  assert(!decode(SDLK_A, SDL_KMOD_LCTRL));
#else
  assert(!decode(SDLK_A, SDL_KMOD_LGUI));
#endif
  assert(decode(SDLK_S, SDL_KMOD_NONE)->type == KeyCharacter && !decode(SDLK_S, command | SDL_KMOD_LALT));
  assert(decode(SDLK_S, command)->type == KeySave);
  const auto saveAs = decode(SDLK_S, command | SDL_KMOD_LSHIFT);
  assert(saveAs && saveAs->type == KeySave && saveAs->shift);
  const auto undo = decode(SDLK_Z, command);
  const auto redo = decode(SDLK_Z, command | SDL_KMOD_RSHIFT);
  const auto alternate = decode(SDLK_Y, command);
  assert(undo && undo->type == KeyUndo && undo->control && !undo->shift);
  assert(redo && redo->type == KeyRedo && redo->control && redo->shift);
  assert(alternate && alternate->type == KeyRedo && alternate->control && !alternate->shift);
  assert(decode(SDLK_LEFT, command)->control);
  const auto partner = decode(SDLK_LEFT, SDL_KMOD_RALT | SDL_KMOD_LSHIFT);
  assert(partner && partner->shift && partner->alt && !partner->control);
  const auto savedMods = SDL_GetModState();
  SDL_SetModState(SDL_KMOD_LALT | SDL_KMOD_RSHIFT);
  glacier::render::sdl::PointerModifiers queued(SDL_GetModState());
  glacier::render::InputEvent pointer;
  queued.apply(pointer);
  assert(pointer.alt && pointer.shift && !pointer.control);

  // A slow frame can drain Ctrl-down, all five wheel ticks and Ctrl-up after
  // SDL has already cleared the live state. The wheel may target a child.
  SDL_SetModState(SDL_KMOD_NONE);
  SDL_Event keyboard{};
  keyboard.key.type = SDL_EVENT_KEY_DOWN;
  keyboard.key.windowID = 1;
  keyboard.key.mod = command;
  queued.observe(keyboard);
  SDL_Event wheel{};
  wheel.wheel.type = SDL_EVENT_MOUSE_WHEEL;
  wheel.wheel.windowID = 2;
  wheel.wheel.y = 1.F;
  for (int tick = 0; tick < 5; ++tick) {
    queued.observe(wheel);
    queued.apply(pointer);
    assert(pointer.control && !pointer.alt && !pointer.shift);
  }

  keyboard.key.type = SDL_EVENT_KEY_UP;
  keyboard.key.mod = SDL_KMOD_NONE;
  queued.observe(keyboard);
  queued.observe(wheel);
  queued.apply(pointer);
  assert(!pointer.control && !pointer.alt && !pointer.shift);

  keyboard.key.type = SDL_EVENT_KEY_DOWN;
  keyboard.key.mod = command | SDL_KMOD_LSHIFT;
  queued.observe(keyboard);
  keyboard.key.type = SDL_EVENT_KEY_UP;
  keyboard.key.mod = command;
  queued.observe(keyboard);
  queued.apply(pointer);
  assert(pointer.control && !pointer.shift);

  SDL_Event focus{};
  focus.window.type = SDL_EVENT_WINDOW_FOCUS_LOST;
  queued.observe(focus);
  queued.apply(pointer);
  assert(!pointer.control && !pointer.shift);
  SDL_SetModState(savedMods);
  assert(!decode(SDLK_F3, command) && !decode(SDLK_F3, SDL_KMOD_LALT));
  const auto next = decode(SDLK_F3, SDL_KMOD_NONE);
  const auto previous = decode(SDLK_F3, SDL_KMOD_RSHIFT);
  assert(next && next->type == KeyFindNext && !next->shift);
  assert(previous && previous->type == KeyFindNext && previous->shift);
#endif

  {
    glacier::LayoutEditor small;
    small.setGeometry({0, 0, 760, 520});
    assert(small.setSource(R"([{"type":"LineEdit","id":"name","x":10,"y":12},{"type":"PushButton","id":"apply","x":1100,"y":920,"text":"Apply"}])"));
    auto* name = small.preview().widget("name");
    auto* apply = small.preview().widget("apply");
    assert(name && apply);
    const auto area = small.preview().geometry();
    const auto visible = [&](const glacier::Widget* widget) {
      return area.contains(glacier::util::rectCenter(widget->geometry()));
    };

    assert(visible(name) && !visible(apply));
    name->setFocused(true);
    assert(small.handleEvent({.type = KeyTab}) && apply->isFocused());
    assert(!visible(name) && visible(apply));
    const auto point = glacier::util::rectCenter(apply->geometry());
    std::string clicked;
    small.action.connect([&](const auto& e) {
      clicked = e.id;
    });

    small.handleEvent({.type = MouseDown, .x = point.x, .y = point.y, .button = 1});
    small.handleEvent({.type = MouseUp, .x = point.x, .y = point.y, .button = 1});
    assert(clicked == "apply");
    assert(small.handleEvent({.type = MouseWheel, .y = 100}));
    assert(small.handleEvent({.type = MouseWheel, .y = 100, .shift = true}));
    assert(visible(name) && !visible(apply));
    small.setGeometry({0, 0, 1450, 1400});
    assert(small.preview().geometry().contains(glacier::util::rectCenter(apply->geometry())));
  }

  {
    glacier::LayoutEditor editor;
    editor.setToolBarVisible(false);
    editor.setGeometry({0, 0, 780, 480});
    editor.setDesignMode(true);
    editor.setPaletteVisible(true);
    glacier::LayoutPalette palette(editor);
    palette.setGeometry({790, 0, 290, 700});
    auto& factory = editor.preview().factory();
    const auto* slider = factory.descriptor("AbstractSlider");
    const auto* button = factory.descriptor("AbstractButton");
    assert(slider && slider->capabilities.numeric && !slider->constructible);
    assert(button && button->capabilities.clickable && !button->constructible);
    assert(!factory.find("AbstractButton") && !factory.find("AbstractSlider"));
    for (const auto& entry : factory.types()) {
      assert(factory.descriptor(entry.name));
    }

    assert(factory.descriptor("TreeView")->capabilities.columns);
    assert(factory.descriptor("DiffView")->capabilities.scrolling);
    assert(factory.descriptor("DoubleSpinBox")->capabilities.numeric);
    assert(factory.descriptor("Slider")->baseClass == "AbstractSlider");
    assert(factory.descriptor("TabWidget")->capabilities.container);
    glacier::WidgetFactory isolated;
    bool invoked = false;
    {
      glacier::WidgetFactory host;
      assert(host.registerNative<LevelToggle>() == 1);
      assert(host.overrideCreator("LevelToggle", [&](glacier::Widget&, const auto&) {
        invoked = true;
        return glacier::WidgetFactory::Control{};
      }));
      assert(host.registerType("Secret", [&](glacier::Widget&, const auto&) {
        invoked = true;
        return glacier::WidgetFactory::Control{};
      }));
      assert(!factory.find("LevelToggle"));
      assert(factory.importNative(host) == 1 && factory.importNative(host) == 0);
    }

    assert(!factory.find("Secret") && !isolated.find("LevelToggle"));
    const auto* descriptor = factory.descriptor("LevelToggle");
    assert(descriptor && descriptor->capabilities.checkable && descriptor->capabilities.tristate && descriptor->customRendering && descriptor->baseClass == "CheckBox");
    glacier::render::RendererConfig config;
    config.backend = glacier::render::BackendType::Null;
    glacier::render::Renderer renderer(config);
    const auto theme = glacier::Theme::glacier();
    renderer.beginFrame(theme);
    palette.render(renderer, theme);
    renderer.endFrame(false);
    assert(editor.paletteItem("LevelToggle").width > 0 && !invoked);
    if (LevelToggle::previews != 1) {
      return 1;
    }

    renderer.beginFrame(theme);
    palette.render(renderer, theme);
    renderer.endFrame(false);
    if (LevelToggle::previews != 1) {
      return 1;
    }

    assert(editor.setSource(R"({"type":"LevelToggle","id":"level","checked":true,"toolTip":"Level","text":"One"})"));
    auto* level = dynamic_cast<LevelToggle*>(editor.preview().widget("level"));
    assert(level && level->isChecked() && level->text() == "One" && level->toolTip() == "Level");
    auto center = glacier::util::rectCenter(level->geometry());
    for (auto type : {MouseDown, MouseUp}) {
      editor.handleEvent({.type = type, .x = center.x, .y = center.y, .button = 1});
    }

    glacier::LayoutProperties properties(editor);
    properties.setGeometry({1100, 0, 350, 1100});
    assert(properties.propertyRect("checked").width > 0);
    auto row = properties.propertyRect("Custom rendering");
    assert(row.width > 0);
    std::string before(editor.source());
    properties.handleEvent({.type = MouseDown, .x = row.right() - 50, .y = row.y + 10, .button = 1});
    properties.handleEvent({.type = TextInput, .text = "override"});
    properties.handleEvent({.type = KeyEnter});
    assert(editor.source() == before && !invoked && !glacier::WidgetFactory::isDesignerPreview());
  }

  {
    glacier::LayoutEditor form;
    form.setGeometry({0, 0, 860, 540});
    form.setDesignMode(true);
    glacier::LayoutProperties properties(form);
    properties.setGeometry({875, 0, 310, 650});
    assert(!form.setSource(R"({"type":"Dial","dialStyle":"unknown"})"));
    assert(!form.setSource(R"({"dialStyle":"volume","type":"Slider"})"));
    assert(form.setSource(R"({"type":"StudioDial","baseClass":"Dial","id":"gain","value":37,"toolTip":"Gain"})"));
    const auto dial = [&] {
      return dynamic_cast<glacier::Dial*>(form.preview().widget("gain"));
    };

    assert(dial() && dial()->dialStyle() == glacier::Dial::Style::Classic);
    const auto center = glacier::util::rectCenter(dial()->geometry());
    for (const auto type : {MouseDown, MouseUp}) {
      assert(form.handleEvent({.type = type, .x = center.x, .y = center.y, .button = 1}));
    }

    glacier::render::RendererConfig config;
    config.backend = glacier::render::BackendType::Null;
    glacier::render::Renderer renderer(config);
    const auto theme = glacier::Theme::glacier();
    for (const auto style : {glacier::Dial::Style::Volume, glacier::Dial::Style::Ring, glacier::Dial::Style::Segmented, glacier::Dial::Style::Needle, glacier::Dial::Style::Balance,
                             glacier::Dial::Style::Orbit, glacier::Dial::Style::Classic}) {
      const auto row = properties.propertyRect("dialStyle");
      assert(row.width > 0);
      assert(properties.handleEvent({.type = MouseDown, .x = row.right() - 50, .y = row.y + 10, .button = 1}));
      renderer.beginFrame(theme);
      properties.render(renderer, theme);
      renderer.endFrame();
      assert(properties.isPopupVisible());
      if (style == glacier::Dial::Style::Classic) {
        for (int i = 0; i < 6; ++i) {
          assert(properties.handleEvent({.type = KeyUp}));
        }
      } else {
        assert(properties.handleEvent({.type = KeyDown}));
      }

      assert(properties.handleEvent({.type = KeyEnter}) && !properties.isPopupVisible());
      assert(dial()->dialStyle() == style && dial()->value() == 37);
    }

    assert(!form.source().contains("dialStyle"));
    assert(form.source().contains("StudioDial") && form.source().contains("baseClass") && form.source().contains("Gain"));
    assert(form.undo() && dial()->dialStyle() == glacier::Dial::Style::Orbit);
    assert(form.redo() && dial()->dialStyle() == glacier::Dial::Style::Classic);
    assert(form.setSource(R"({"dialStyle":"volume","id":"gain","type":"Dial","min":-20,"max":20})"));
    assert(dial()->dialStyle() == glacier::Dial::Style::Volume);
    const auto bounds = dial()->geometry();
    dial()->setValueFromPoint({bounds.x + bounds.width / 2, bounds.y});
    assert(dial()->value() == 0);
  }

  {
    glacier::LayoutEditor form;
    form.setToolBarVisible(false);
    form.setGeometry({0, 0, 720, 400});
    assert(form.setSource(R"([{"text":"Name","id":"caption","x":12,"y":24,"width":92,"height":28},
      {"type":"HBox","x":130,"y":14,"width":520,"height":48,"children":[{"type":"LineEdit","id":"name"},{"type":"PushButton","id":"go","text":"Run"}]},
      {"type":"CheckBox","text":"Save","id":"save","x":130,"y":114,"width":150,"height":28}])"));
    const auto hit = [&](std::string_view id, int button = 1) {
      const auto point = glacier::util::rectCenter(form.preview().widget(id)->geometry());
      assert(form.handleEvent({.type = MouseDown, .x = point.x, .y = point.y, .button = button}));
      form.handleEvent({.type = MouseUp, .x = point.x, .y = point.y, .button = button});
    };

    auto key = [&](glacier::render::InputEventType type) {
      assert(form.handleEvent({.type = type}));
    };

    const auto buddy = [&] {
      return static_cast<glacier::Label*>(form.preview().widget("caption"))->buddyId();
    };

    auto order = [&] {
      std::string result;
      for (const auto* item : glacier::FocusChain(form.preview()).tabStops()) {
        result += item->objectName();
      }

      return result;
    };

    form.setMode(glacier::LayoutEditor::Mode::Buddies);
    hit("caption");
    hit("name");
    assert(buddy() == form.preview().widget("name")->objectId() && form.preview().connections().empty());
    key(KeyHome);
    key(KeyEnter);
    key(KeyTab);
    key(KeyEnter);
    assert(!buddy());
    key(KeyHome);
    key(KeyEnter);
    key(KeyEnd);
    key(KeyEscape);
    assert(!buddy());
    assert(form.undo() && buddy());
    form.setMode(glacier::LayoutEditor::Mode::TabOrder);
    assert(order() == "namegosave");
    hit("save");
    hit("go");
    assert(order() == "savegoname");
    assert(form.undo() && order() == "savenamego");
    assert(form.redo() && order() == "savegoname");
    hit("go", 3);
    assert(order() == "savename");
    key(KeyHome);
    key(KeyRight);
    key(KeySpace);
    assert(order() == "savenamego");
    key(KeyHome);
    key(KeyEnter);
    assert(order() == "namesavego");
    auto* name = form.preview().widget("name");
    form.setMode(glacier::LayoutEditor::Mode::Preview);
    assert(form.preview().widget("name") == name && buddy() == name->objectId());
    assert(form.preview().handleEvent({.type = KeyTab}) && name->isFocused());
    assert(form.preview().handleEvent({.type = KeyTab}) && form.preview().widget("save")->isFocused());
  }

  {
    glacier::LayoutEditor wires;
    wires.setToolBarVisible(false);
    wires.setGeometry({0, 0, 425, 205});
    wires.setConnectionMode(true);
    assert(wires.setSource(R"([{"type":"Dial","id":"d","width":130,"height":80,"x":12,"y":10},{"type":"SpinBox","id":"s","x":180,"y":30}])"));
    const auto dialBounds = wires.preview().widget("d")->geometry();
    const auto spinCenter = glacier::util::rectCenter(wires.preview().widget("s")->geometry());
    const auto drop = [&](glacier::Vec2 point) {
      assert(wires.handleEvent({.type = MouseDown, .x = spinCenter.x, .y = spinCenter.y, .button = 1}));
      assert(wires.handleEvent({.type = MouseUp, .x = point.x, .y = point.y, .button = 1}));
      wires.handleEvent({.type = KeyEnter});
    };

    drop({dialBounds.x + 3, dialBounds.y + 3});
    assert(wires.preview().connections().empty());
    drop(glacier::util::rectCenter(dialBounds));
    assert(wires.preview().connections().size() == 1);
    assert(wires.setSource(
        R"([{"type":"CheckBox","id":"a","text":"First","tristate":true,"x":10,"y":8},{"type":"CheckBox","id":"b","text":"Second","tristate":true,"x":170,"y":8},{"id":"label","text":"Caption","x":10,"y":60}])"));
    const auto connect = [&](std::string_view from, std::string_view to, bool shift = false, int button = 1) {
      const auto start = glacier::util::rectCenter(wires.preview().widget(from)->geometry());
      const auto end = glacier::util::rectCenter(wires.preview().widget(to)->geometry());
      assert(wires.handleEvent({.type = MouseDown, .x = start.x, .y = start.y, .button = button, .shift = shift}));
      assert(wires.handleEvent({.type = MouseUp, .x = end.x, .y = end.y, .button = button}));
    };

    const auto pick = [&](int up) {
      assert(wires.handleEvent({.type = KeyEnd}));
      while (up-- > 0) {
        assert(wires.handleEvent({.type = KeyUp}));
      }

      assert(wires.handleEvent({.type = KeyEnter}));
    };

    const auto expect = [&](std::string_view signal, std::string_view slot) {
      assert(!wires.preview().connections().empty());
      const auto& last = wires.preview().connections().back();
      assert(last.signal == signal && last.slot == slot);
    };

    connect("a", "b");
    pick(0);
    expect("enabledChanged", "setEnabled");
    connect("a", "b");
    pick(0);
    assert(wires.preview().connections().empty());
    connect("b", "a");
    pick(1);
    expect("visibilityChanged", "setVisible");
    connect("a", "b");
    pick(2);
    expect("textChanged", "setText");
    connect("a", "b");
    pick(3);
    expect("checkStateChanged", "setCheckState");
    connect("a", "b");
    pick(4);
    expect("checkStateChanged", "setChecked");
    connect("label", "a");
    pick(2);
    expect("textChanged", "setText");
    assert(!wires.source().contains("buddy"));
    connect("label", "a", false, 3);
    pick(2);
    assert(wires.preview().connections().size() == 4 && !wires.source().contains("buddy"));
    const auto current = std::string(wires.source());
    connect("a", "b");
    assert(wires.handleEvent({.type = MouseWheel, .y = -2}));
    assert(wires.handleEvent({.type = KeyEscape}));
    assert(wires.source() == current);
  }

  glacier::Widget panel;
  auto* editor = panel.emplaceChild<glacier::LayoutEditor>();
  editor->setGeometry({12, 36, 1040, 600});
  assert(editor->parentWidget() == &panel);
  constexpr auto layout = R"(["Name",{"type":"PushButton","id":"run","text":"Run","action":"go"}])";
  assert(editor->setSource(layout));
  auto* run = editor->preview().widget("run");
  assert(run);
  glacier::JsonLayoutEvent lastEvent;
  editor->action.connect([&](const auto& event) {
    lastEvent = event;
  });

  const auto bounds = run->geometry();
  glacier::render::InputEvent click{.type = MouseDown, .x = bounds.x + bounds.width / 2, .y = bounds.y + bounds.height / 2, .button = 1};
  editor->handleEvent(click);
  click.type = MouseUp;
  editor->handleEvent(click);
  assert(lastEvent.id == "run" && lastEvent.action == "go");

  auto* script = dynamic_cast<glacier::ScriptEditor*>(editor->findChild("ScriptEditor"));
  assert(script && !editor->isJsonVisible());
  const auto fullWidth = editor->preview().geometry().width;
  assert(fullWidth > 980);
  editor->setJsonVisible(true);
  assert(editor->isJsonVisible() && editor->preview().geometry().width < fullWidth);
  assert(editor->handleEvent({.type = KeyTab, .shift = true}));
  assert(script->isFocused());
  assert(editor->handleEvent({.type = TextInput, .text = "#"}));
  assert(!editor->isValid() && !editor->error().empty());
  assert(editor->preview().widget("run") == run);
  assert(editor->handleEvent({.type = KeyUndo}) && editor->isValid() && editor->source() == layout);
  assert(editor->handleEvent({.type = KeyRedo}) && !editor->isValid());
  assert(editor->undo());
  assert(!editor->undo());

  click = {.type = MouseDown, .x = 96, .y = 56, .button = 1};
  editor->handleEvent(click);
  click.type = MouseUp;
  editor->handleEvent(click);
  assert(editor->source().contains("\"Label\"") && editor->isValid());
  assert(!editor->redo());
  assert(editor->undo() && editor->source() == layout);

  std::error_code ec;
  const auto directory = std::filesystem::temp_directory_path(ec) / ("glacier-editor-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  assert(!ec && std::filesystem::create_directory(directory, ec));
  const auto file = directory / "form.json";
  assert(editor->save(file));
  assert(!editor->setSource("{"));
  assert(!editor->save(file));
  assert(editor->load(file) && editor->source() == layout);
  assert(!editor->load(directory / "missing.json") && editor->source() == layout);
  assert(!editor->save(directory / "missing" / "form.json"));
  assert(std::filesystem::remove(file, ec));
  assert(std::filesystem::remove(directory, ec));

  editor->setDesignMode(true);
  assert(editor->designMode() && editor->snapToGrid());
  const auto area = editor->preview().geometry();
  assert(editor->isPaletteVisible());
  const auto sample = editor->paletteItem("Label");
  assert(sample.width > 0);
  const auto drag = [&](glacier::Vec2 start, glacier::Vec2 end) {
    const std::string before(editor->source());
    assert(editor->handleEvent({.type = MouseDown, .x = start.x, .y = start.y, .button = 1}));
    assert(editor->handleEvent({.type = MouseMove, .x = end.x, .y = end.y, .leftButtonHeld = true}));
    assert(editor->source() == before);
    assert(editor->handleEvent({.type = MouseUp, .x = end.x, .y = end.y, .button = 1}));
  };

  drag(sample.pos() + glacier::Vec2{10, 10}, area.pos() + glacier::Vec2{51, 162});
  assert(editor->isValid() && editor->preview().isCanvas());
  const auto position = [&](int i) {
    return editor->preview().childAt(i)->geometry().pos() - area.pos();
  };

  assert(editor->selectedIndex() == 2 && (position(2) == glacier::Vec2{48, 160}));
  assert(editor->undo() && editor->source() == layout && !editor->preview().isCanvas());
  assert(editor->redo() && editor->preview().childCount() == 3);

  editor->setSnapToGrid(false);
  drag(area.pos() + glacier::Vec2{50, 162}, area.pos() + glacier::Vec2{83, 211});
  assert((position(2) == glacier::Vec2{81, 209}));
  assert(editor->handleEvent({.type = KeyRight}));
  assert(editor->handleEvent({.type = KeyDown, .shift = true}));
  assert((position(2) == glacier::Vec2{82, 217}));
  const auto start = editor->preview().childAt(2)->geometry();
  drag({start.right(), start.bottom()}, {start.right() + 23, start.bottom() + 6});
  assert((editor->preview().childAt(2)->geometry().size() == glacier::Size{start.width + 23, start.height + 6}));
  assert(editor->handleEvent({.type = KeyDelete}));
  assert(editor->selectedIndex() == -1 && editor->preview().childCount() == 2);
  assert(editor->undo() && editor->preview().childCount() == 3);
  editor->setDesignMode(false);
  lastEvent = {};
  run = editor->preview().widget("run");
  assert(run);
  click = {.type = MouseDown, .x = run->geometry().x + 4, .y = run->geometry().y + 4, .button = 1};
  editor->handleEvent(click);
  click.type = MouseUp;
  editor->handleEvent(click);
  assert(lastEvent.action == "go");
  editor->setJsonVisible(false);
  editor->setConnectionMode(true);
  assert(editor->setSource(R"([{"type":"PushButton","text":"Run","x":16,"y":48},{"text":"Status","x":416,"y":48},{"type":"LineEdit","x":416,"y":144}])"));
  const auto point = [&](int index) {
    return editor->preview().childAt(index)->geometry().pos() + glacier::Vec2{4, 4};
  };

  drag(point(0), point(1));
  assert(editor->handleEvent({.type = MouseDown, .x = point(1).x + 5, .y = point(1).y + 5, .button = 1}));
  assert(editor->preview().connections().size() == 1 && editor->preview().connections()[0].slot == "show");
  editor->setMode(glacier::LayoutEditor::Mode::Buddies);
  drag(point(1), point(2));
  assert(editor->source().contains("buddy"));
  assert(editor->undo() && !editor->source().contains("buddy"));
  assert(editor->undo() && editor->preview().connections().empty());
  editor->setDesignMode(true);
  const auto check = editor->paletteItem("CheckBox");
  assert(check.width > 0);
  drag(check.pos() + glacier::Vec2{120, 14}, area.pos() + glacier::Vec2{80, 200});
  assert(editor->preview().childAt(3)->styleType() == "CheckBox");
  assert(!editor->source().contains("baseClass"));
  assert(editor->undo() && editor->preview().childCount() == 3);
  editor->setPaletteVisible(false);
  assert(!editor->isPaletteVisible() && editor->preview().geometry().width > area.width);
  editor->setPaletteVisible(true);
  const auto labelItem = editor->paletteItem("Label");
  const glacier::Vec2 title = labelItem.pos() + glacier::Vec2{10, -12};
  assert(editor->handleEvent({.type = MouseDown, .x = title.x, .y = title.y, .button = 1}));
  assert(editor->paletteItem("Label").width == 0);
  assert(editor->handleEvent({.type = MouseDown, .x = title.x, .y = title.y, .button = 1}));
  assert(editor->paletteItem("Label").width > 0);
  const auto filter = labelItem.pos() + glacier::Vec2{20, -42};
  assert(editor->handleEvent({.type = MouseDown, .x = filter.x, .y = filter.y, .button = 1}));
  assert(editor->handleEvent({.type = TextInput, .text = "Slider"}));
  assert(editor->handleEvent({.type = KeySelectAll}));
  assert(editor->handleEvent({.type = TextInput, .text = "dIaL"}));
  assert(editor->paletteItem("Dial").width > 0 && editor->paletteItem("Label").width == 0);
  for (int i = 0; i < 4; ++i) {
    assert(editor->handleEvent({.type = KeyBackspace}));
  }

  // A composite can depend on another palette entry registered later. Only
  // valid samples can be dropped, and they retain their type on reload.
  glacier::DiagnosticBag diagnostics(glacier::DiagnosticBag::Sink{});
  auto& preview = editor->preview();

  struct BadgeCheck final : glacier::CheckBox {
    std::string_view styleType() const noexcept override {
      return "BadgeCheck";
    }
  };

  auto& factory = preview.factory();
  assert(factory.registerType<BadgeCheck>("BadgeCheck"));
  assert(factory.registerType<glacier::Widget>("BadgeIcon", "Custom", "Label"));
  assert(factory.baseClass("BadgeIcon") == "Label");
  assert(factory.baseClass("CheckBox").empty());
  assert(!factory.overrideCreator("Missing", *factory.find("Label")));
  assert(!factory.overrideCreator("Label", {}));
  glacier::WidgetFactory copy = factory;
  assert(copy.overrideCreator("CheckBox", *factory.find("BadgeCheck")));
  assert(copy.baseClass("CheckBox").empty() && copy.types().size() == factory.types().size());
  assert(preview.registerLayout("Badge", R"(["Status",{"id":"control","type":"BadgeButton"}])", diagnostics));
  assert(factory.descriptor("Badge")->capabilities.container);
  assert(preview.registerLayout("Recursive", R"({"type":"Recursive"})", diagnostics));
  assert(editor->setSource("[]"));
  assert(!editor->paletteItem("Badge").width && !editor->paletteItem("Recursive").width);
  assert(preview.registerLayout("BadgeButton", glacier::LayoutDefinition{.root = {.type = "PushButton", .id = "control", .text = "Ready"}}, diagnostics));
  assert(editor->setSource("[]"));
  assert(editor->paletteItem("Badge").width && !editor->paletteItem("Recursive").width);
  assert(editor->handleEvent({.type = MouseDown, .x = filter.x, .y = filter.y, .button = 1}));
  assert(editor->handleEvent({.type = TextInput, .text = "badge"}));
  const auto badge = editor->paletteItem("Badge");
  assert(badge.width > 0 && badge.height > 34);
  drag(badge.pos() + glacier::Vec2{12, 12}, preview.geometry().pos() + glacier::Vec2{32, 48});
  assert(editor->isValid() && editor->selectedIndex() == 0);
  assert(preview.childCount() == 1 && preview.isCanvas());
  assert(editor->source().contains(R"("Badge")") && !editor->source().contains("BadgeButton"));
  const std::string saved(editor->source());
  assert(editor->undo() && preview.childCount() == 0);
  assert(editor->setSource(saved) && preview.childCount() == 1);
  assert(preview.childAt(0)->geometry().height > 32);
  assert(editor->setSource("[]"));
  const auto custom = editor->paletteItem("BadgeCheck");
  assert(custom.width > 0);
  drag(custom.pos() + glacier::Vec2{12, 12}, preview.geometry().pos() + glacier::Vec2{32, 48});
  assert(editor->isValid() && dynamic_cast<BadgeCheck*>(preview.childAt(0)));
  assert(editor->source().contains(R"("baseClass":"CheckBox")"));
  glacier::JsonLayout standalone;
  assert(standalone.load(editor->source(), diagnostics));
  assert(standalone.childAt(0)->styleType() == "CheckBox");
  assert(editor->undo() && preview.childCount() == 0);
  assert(editor->redo() && dynamic_cast<BadgeCheck*>(preview.childAt(0)));
  assert(editor->setSource(saved));
  assert(editor->handleEvent({.type = MouseDown, .x = filter.x, .y = filter.y, .button = 1}));
  for (int i = 0; i < 5; ++i) {
    assert(editor->handleEvent({.type = KeyBackspace}));
  }

  {
    glacier::LayoutEditor captions;
    captions.setGeometry({0, 0, 1060, 560});
    captions.setDesignMode(true);
    assert(!captions.findChild("translatable"));
    glacier::LayoutProperties inspector(captions);
    inspector.setGeometry({1080, 0, 320, 720});
    constexpr auto original = R"([{"type":"HBox","children":["Name",{"type":"Slider","id":"level"}]}])";
    assert(captions.setSource(original));
    const auto label = [&]() {
      return dynamic_cast<glacier::Label*>(captions.preview().childAt(0)->children()[0].get());
    };

    auto press = [&](const glacier::Widget& target) {
      const auto center = glacier::util::rectCenter(target.geometry());
      for (const auto type : {MouseDown, MouseUp}) {
        assert(captions.handleEvent({.type = type, .x = center.x, .y = center.y, .button = 1}));
      }
    };

    press(*label());
    assert((captions.selectedPath() == std::vector<size_t>{0, 0}));

    auto mark = [&] {
      auto rect = inspector.propertyRect("translatable");
      assert(rect.width > 0);
      assert(inspector.handleEvent({.type = MouseDown, .x = rect.right() - 50, .y = rect.y + 10, .button = 1}));
    };

    mark();
    assert(captions.source().contains("translatable"));
    const auto marked = std::string(captions.source());
    glacier::translations().setPseudoTranslationEnabled(true);
    assert(label()->text() == glacier::tr("Name") && label()->text() != "Name");
    assert(captions.source() == marked);
    assert(captions.undo() && captions.source() == original);
    assert(label()->text() == "Name");
    assert(captions.redo());
    assert((captions.selectedPath() == std::vector<size_t>{0, 0}));
    assert(!captions.replaceSelection("{") && captions.source() == marked && captions.isValid());
    mark();
    assert(!captions.source().contains("translatable") && label()->text() == "Name");
    glacier::translations().setPseudoTranslationEnabled(false);
    press(*captions.preview().widget("level"));
    const auto unmarked = std::string(captions.source());
    mark();
    assert(captions.source() == unmarked);
    assert((captions.selectedPath() == std::vector<size_t>{0, 1}));
    assert(captions.setSource(R"([{"type":"Slider","id":"level","toolTip":"Volume"}])"));
    press(*captions.preview().widget("level"));
    mark();
    assert(captions.source().contains("translatable"));
    glacier::translations().setPseudoTranslationEnabled(true);
    assert(captions.preview().widget("level")->toolTip() == glacier::tr("Volume"));
    glacier::translations().setPseudoTranslationEnabled(false);
    assert(captions.setSource(R"({"type":"PushButton","id":"save","text":"Save"})"));
    press(*captions.preview().widget("save"));
    mark();
    assert(captions.preview().widget("save"));
    assert(!captions.replaceSelection("[]"));
    captions.setDesignMode(false);
    assert(captions.selectedPath().empty());
  }

  editor->setGeometry({0, 0, 800, 360});
  const auto startY = editor->paletteItem("Dial").y;
  editor->handleEvent({.type = MouseMove, .x = editor->paletteItem("Dial").x + 12, .y = 180});
  assert(editor->handleEvent({.type = MouseWheel, .y = -3}));
  assert(editor->paletteItem("Dial").y < startY);
}
