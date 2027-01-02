#include "glacier/core/DiagnosticBag.hpp"
#include "glacier/core/LayoutDirection.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Transition.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/layout/HBoxLayout.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/containers/ScrollArea.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "TestSupport.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>

namespace {
namespace render = glacier::render;
namespace util = glacier::util;
using enum render::InputEventType;
using enum glacier::LayoutDirection;
using glacier::Rect;
using glacier::ScrollArea;
using glacier::Vec2;
using glacier::Widget;

struct Fixture {
  static constexpr Rect skFrame{.x = 15, .y = 20, .width = 220, .height = 160};
  ScrollArea area;
  Widget* content = area.emplaceChild<Widget>();

  Fixture() {
    area.setLayoutDirection(LeftToRight);
    area.setGeometry(skFrame);
    content->setMinimumSize({.width = 100, .height = 640});
    area.setContentWidget(content);
  }

  bool send(render::InputEventType type, Vec2 point, int button = 0) {
    return area.handleScrollBarEvent({.type = type, .x = point.x, .y = point.y, .button = button});
  }
};

void drag() {
  Fixture fixture;
  auto& area = fixture.area;
  const auto track = area.scrollbarTrackRect();
  area.setScrollOffsetY(120);
  const auto thumb = area.scrollbarThumbRect();
  for (const float grabY : {thumb.y, thumb.y + .25F, thumb.bottom() - .25F, thumb.bottom()}) {
    const Vec2 grab{.x = track.x - 4, .y = grabY};
    CHECK(!fixture.send(MouseDown, grab, 3));
    CHECK(fixture.send(MouseDown, grab, 1));
    CHECK(area.isPressed() && area.scrollOffsetY() == 120);
    CHECK(fixture.send(MouseMove, {.x = track.x - 120, .y = grabY + 10}));
    CHECK(area.scrollOffsetY() > 120);
    CHECK(fixture.send(MouseMove, grab));
    CHECK(std::abs(area.scrollOffsetY() - 120) < .001F);
    CHECK(fixture.send(MouseUp, grab, 1));
    CHECK(!area.isPressed() && area.isHovered());
    area.setScrollOffsetY(120);
  }

  const Vec2 end{.x = track.right() + 1, .y = track.bottom() + 35};
  CHECK(fixture.send(MouseDown, util::rectCenter(thumb), 1));
  fixture.send(MouseLeave, {});
  CHECK(!area.isHovered() && area.isPressed());
  CHECK(area.handleScrollBarEvent({.type = MouseMove, .x = end.x, .y = end.y, .leftButtonHeld = true}));
  CHECK(fixture.send(MouseUp, end, 1));
  CHECK(area.scrollOffsetY() == area.maxScrollY() && !area.isPressed());
  CHECK(fixture.content->geometry().bottom() == Fixture::skFrame.bottom());

  const Vec2 start{.x = track.x, .y = track.y};
  CHECK(fixture.send(MouseDown, start, 1));
  CHECK(area.scrollOffsetY() == 0 && area.isPressed());
  CHECK(area.handleScrollBarEvent({.type = KeyEscape}));
  CHECK(!area.isPressed() && !fixture.send(MouseUp, end, 1));

  CHECK(fixture.send(MouseDown, start, 1));
  area.handleScrollBarEvent({.type = MouseMove, .x = end.x, .y = end.y, .leftButtonHeld = false});
  CHECK(!area.isPressed() && area.scrollOffsetY() == 0);
  CHECK(fixture.send(MouseDown, start, 1));
  fixture.send(FocusLost, {});
  CHECK(!area.isPressed() && !area.isHovered() && !area.isFocused());
  CHECK(!fixture.send(MouseMove, end));
}

void range() {
  Fixture fixture;
  auto& area = fixture.area;
  constexpr auto middle = util::rectCenter(Fixture::skFrame);
  CHECK(!area.handleWheel(-1, {.x = 0, .y = 0}));
  CHECK(!area.handleWheel(0, middle));
  CHECK(!area.handleWheel(std::numeric_limits<float>::quiet_NaN(), middle));
  CHECK(area.handleWheel(-.25F, middle) && area.scrollOffsetY() == 7);
  const auto thumb = util::rectCenter(area.scrollbarThumbRect());
  CHECK(fixture.send(MouseDown, thumb, 1));
  area.setEnabled(false);
  CHECK(!area.isPressed() && !area.isHovered());
  CHECK(!area.handleWheel(-1, middle) && !fixture.send(MouseDown, thumb, 1));
  CHECK(area.scrollOffsetY() == 7);
  area.setEnabled(true);
  CHECK(fixture.send(MouseDown, thumb, 1));
  area.setVisible(false);
  CHECK(!area.isPressed() && !area.handleWheel(-1, middle));
  area.setVisible(true);
  CHECK(fixture.send(MouseDown, thumb, 1));
  fixture.content->setMinimumSize({.width = 100, .height = 40});
  area.setGeometry(Fixture::skFrame);
  CHECK(!area.isPressed() && area.scrollOffsetY() == 0 && area.maxScrollY() == 0);
  CHECK(area.scrollbarTrackRect().width == 0 && !fixture.send(MouseDown, thumb, 1));
  CHECK(fixture.content->geometry() == Fixture::skFrame);
  area.setAutoHideScrollBar(false);
  CHECK(area.scrollbarTrackRect().height > 0 && area.scrollbarThumbRect() == area.scrollbarTrackRect());
  CHECK(!fixture.send(MouseDown, thumb, 1) && !area.handleWheel(-1, middle));

  fixture.content->setMinimumSize({.width = 100, .height = 260});
  area.setGeometry({.x = 10, .y = 20, .width = 8, .height = 12});
  const auto small = area.scrollbarThumbRect();
  CHECK(small.height > 0 && small.height < area.scrollbarTrackRect().height);
  CHECK(fixture.send(MouseDown, util::rectCenter(small), 1));
  CHECK(fixture.send(MouseUp, {.x = 10, .y = 60}, 1));
  CHECK(area.scrollOffsetY() == area.maxScrollY());
}

void direction() {
  Fixture fixture;
  auto& area = fixture.area;
  const auto old = area.scrollbarThumbRect();
  CHECK(fixture.send(MouseDown, util::rectCenter(old), 1));
  area.setLayoutDirection(RightToLeft);
  CHECK(!fixture.send(MouseUp, util::rectCenter(old), 1));
  CHECK(!area.isPressed() && fixture.content->geometry().x == Fixture::skFrame.x + 10);
  const auto mirrored = glacier::visualRect(old, Fixture::skFrame, true);
  CHECK(area.scrollbarThumbRect() == mirrored);
  CHECK(!fixture.send(MouseDown, util::rectCenter(old), 1));
  CHECK(fixture.send(MouseDown, util::rectCenter(mirrored), 1));
  CHECK(fixture.send(MouseUp, {.x = 0, .y = Fixture::skFrame.bottom() + 5}, 1));
  CHECK(area.scrollOffsetY() == area.maxScrollY());
}

void directionWithoutGutter() {
  Widget parent;
  parent.setLayoutDirection(LeftToRight);
  auto* area = parent.emplaceChild<ScrollArea>();
  auto* content = area->emplaceChild<Widget>();
  auto* row = content->setLayout<glacier::HBoxLayout>();
  row->setMargins({});
  auto* leading = content->emplaceChild<Widget>();
  leading->setFixedWidth(56);
  row->addWidget(leading);
  row->addStretch();
  area->setGeometry(Fixture::skFrame);
  area->setContentWidget(content);
  CHECK(area->maxScrollY() == 0 && content->geometry() == Fixture::skFrame);
  const auto original = leading->geometry();
  CHECK(original.x == Fixture::skFrame.x && original.width == 56);
  parent.setLayoutDirection(RightToLeft);
  area->setGeometry(Fixture::skFrame);
  CHECK(content->geometry() == Fixture::skFrame);
  CHECK(leading->geometry() == glacier::visualRect(original, Fixture::skFrame, true));
  parent.setLayoutDirection(LeftToRight);
  area->setGeometry(Fixture::skFrame);
  CHECK(leading->geometry() == original);
}

void focusAndWheel() {
  Fixture fixture;
  auto& area = fixture.area;
  auto* child = fixture.content->emplaceChild<ScrollArea>();
  child->setGeometry({.x = 35, .y = 40, .width = 140, .height = 80});
  auto* sheet = child->emplaceChild<Widget>();
  sheet->setMinimumSize({.width = 80, .height = 180});
  child->setContentWidget(sheet);
  auto* editor = sheet->emplaceChild<glacier::LineEdit>();
  editor->setText("Sample");
  editor->setGeometry({.x = 40, .y = 48, .width = 96, .height = 24});
  glacier::FocusChain chain(area);
  const auto key = [&](render::InputEventType type) {
    return chain.handleEvent({.type = type});
  };
  CHECK(key(KeyTab) && chain.current() == &area);
  CHECK(key(KeyDown) && area.scrollOffsetY() == 28);
  CHECK(key(KeyEnd) && area.scrollOffsetY() == area.maxScrollY());
  CHECK(key(KeyHome) && area.scrollOffsetY() == 0);
  CHECK(key(KeySpace) && area.scrollOffsetY() == Fixture::skFrame.height);
  CHECK(chain.handleEvent({.type = KeySpace, .shift = true}) && area.scrollOffsetY() == 0);
  CHECK(key(KeyTab) && chain.current() == child);
  CHECK(key(KeyTab) && chain.current() == editor);
  key(KeyEnd);
  CHECK(child->scrollOffsetY() == 0 && area.scrollOffsetY() == 0);
  CHECK(!child->handleScrollBarEvent({.type = KeyDown}));

  chain.handleEvent({.type = MouseMove, .x = 60, .y = 90});
  CHECK(chain.handleEvent({.type = MouseWheel, .y = -1}));
  CHECK(child->scrollOffsetY() == 28 && area.scrollOffsetY() == 0);
  child->setScrollOffsetY(child->maxScrollY());
  CHECK(chain.handleEvent({.type = MouseWheel, .y = -1}));
  CHECK(area.scrollOffsetY() == 28);
  key(MouseLeave);
  CHECK(!chain.handleEvent({.type = MouseWheel, .y = -1}));
  const auto grip = util::rectCenter(area.scrollbarThumbRect());
  CHECK(chain.handleEvent({.type = MouseDown, .x = grip.x, .y = grip.y, .button = 1}));
  CHECK(chain.current() == &area && area.isPressed());
  CHECK(key(KeyEscape) && !area.isPressed());
  CHECK(key(KeyHome) && area.scrollOffsetY() == 0);
}

void formInput() {
  glacier::JsonLayout form;
  glacier::DiagnosticBag diagnostics;
  CHECK(form.load(R"({"type":"VBox","padding":0,"children":[{"type":"ScrollArea","id":"icons","stretch":1}]})", diagnostics));
  form.setGeometry(Fixture::skFrame);
  auto* area = dynamic_cast<ScrollArea*>(form.widget("icons"));
  CHECK(area != nullptr);
  auto* content = area->emplaceChild<Widget>();
  content->setMinimumSize({.width = 100, .height = 640});
  area->setContentWidget(content);
  const auto middle = util::rectCenter(area->geometry());
  form.handleEvent({.type = MouseMove, .x = middle.x, .y = middle.y});
  CHECK(form.handleEvent({.type = MouseWheel, .y = -1}));
  CHECK(area->scrollOffsetY() == 28);
  const auto grip = util::rectCenter(area->scrollbarThumbRect());
  CHECK(form.handleEvent({.type = MouseDown, .x = grip.x, .y = grip.y, .button = 1}));
  CHECK(area->isPressed());
  CHECK(form.handleEvent({.type = MouseUp, .x = middle.x, .y = Fixture::skFrame.bottom() + 10, .button = 1}));
  CHECK(!area->isPressed() && area->scrollOffsetY() == area->maxScrollY());
}

void appearance(render::Renderer& renderer, float scale) {
  Fixture fixture;
  auto& area = fixture.area;
  renderer.window().setUserScale(scale);
  auto theme = glacier::Theme::dark();
  theme.metrics.transitionMs = 100;
  theme.palette.systemColors = true;
  const auto frame = [&](int elapsed) {
    renderer.beginFrame(renderer.window(), theme, glacier::FrameClock::time_point{} + std::chrono::milliseconds(elapsed));
    area.render(renderer, theme);
    renderer.endFrame(false);
    return area.scrollbarThumbRect();
  };

  const auto idle = frame(0);
  CHECK(std::abs((renderer.pixelSize() * scale) - 1.F) < .001F);
  const auto point = util::rectCenter(idle);
  CHECK(fixture.send(MouseMove, point));
  CHECK(frame(10) == idle);
  const auto half = frame(60);
  const auto hover = frame(110);
  CHECK(half.width > idle.width && half.width < hover.width);
  CHECK(fixture.send(MouseDown, point, 1));
  CHECK(frame(120) == hover);
  const auto pressed = frame(220);
  CHECK(pressed.width > hover.width && pressed.y == idle.y && pressed.height == idle.height);
  CHECK(fixture.send(MouseUp, point, 1));
  CHECK(frame(230) == pressed);
  CHECK(frame(330) == hover);
  fixture.send(MouseLeave, {});
  theme.metrics.transitionMs = 0;
  CHECK(frame(340) == idle);

  CHECK(area.setStyleSheet("ScrollBar { color: #123456; } ScrollBar:hover { color: #e78c92; } ScrollBar:pressed { color: #7b3acf; }"));
  const auto hasColor = [&](int ms, unsigned rgb) {
    frame(ms);
    const auto ink = glacier::Color::fromHex(rgb).toABGR32();
    return std::ranges::any_of(renderer.drawList().vertices, [ink](const auto& vertex) {
      return vertex.colorABGR == ink;
    });
  };

  CHECK(hasColor(350, 0x123456));
  CHECK(fixture.send(MouseMove, point));
  CHECK(hasColor(360, 0xe78c92));
  CHECK(fixture.send(MouseDown, point, 1));
  CHECK(hasColor(370, 0x7b3acf));
}
} // namespace

int main() {
  drag();
  range();
  direction();
  directionWithoutGutter();
  focusAndWheel();
  formInput();
  render::Renderer renderer({.backend = render::BackendType::Null});
  CHECK(renderer.isValid());
  for (const float scale : {1.F, 1.25F, 1.75F, 2.F}) {
    appearance(renderer, scale);
  }
}
