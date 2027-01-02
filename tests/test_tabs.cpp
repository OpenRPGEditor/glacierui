#include "glacier/core/LayoutDirection.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/containers/TabWidget.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <source_location>
#include <string>

namespace {
void check(bool ok, std::source_location line = std::source_location::current()) {
  if (!ok) {
    std::fprintf(stderr, "Tab check failed on line %u\n", line.line());
    std::exit(EXIT_FAILURE);
  }
}

void checkSideButtons() {
  using enum glacier::render::InputEventType;
  using enum glacier::TabWidget::Side;
  using glacier::util::rectCenter;
  glacier::TabWidget tabs;
  tabs.setGeometry({.x = 30, .y = 21, .width = 900, .height = 140});
  tabs.addTab("Actors");
  tabs.addTab("Classes");
  tabs.setMovable(true);
  tabs.setTabsClosable(true);
  tabs.setAddButtonVisible(true);
  tabs.setScrollButtonsVisible(true);
  const auto mouse = [&](glacier::render::InputEventType type, glacier::Rect rect, int button = 1) {
    const auto point = rectCenter(rect);
    return tabs.handleEvent({.type = type, .x = point.x, .y = point.y, .button = button});
  };

  check(tabs.tabButtonRect(1, Leading) == glacier::Rect{} && tabs.barButtonRect(Trailing) == glacier::Rect{});
  check(!tabs.mouseNavigationEnabled() && !mouse(MouseDown, tabs.tabRect(0), 5));
  tabs.setBarButton(Leading, "Filter");
  tabs.setBarButton(Trailing, "Menu");
  tabs.setTabButton(1, Leading, "Pin");
  tabs.setTabButton(1, Trailing, "Edit");
  const auto leading = tabs.tabButtonRect(1, Leading);
  const auto trailing = tabs.tabButtonRect(1, Trailing);
  const auto first = tabs.barButtonRect(Leading);
  const auto last = tabs.barButtonRect(Trailing);
  check(leading.width >= 24 && leading.height >= 24 && leading.right() < trailing.x && trailing.right() <= tabs.tabCloseRect(1).x);
  check(first.right() <= tabs.tabRect(0).x && tabs.addButtonRect().right() <= last.x);
  check(tabs.scrollButtonRect(true).right() <= tabs.addButtonRect().x);
  int actions = 0;
  int barActions = 0;
  tabs.tabButtonClicked.connect([&](int index, glacier::TabWidget::Side side) {
    check(index == 1 && side == Trailing);
    ++actions;
  });

  tabs.barButtonClicked.connect([&](glacier::TabWidget::Side side) {
    check(side == Leading);
    ++barActions;
  });

  check(mouse(MouseDown, leading) && mouse(MouseUp, trailing) && actions == 0);
  check(mouse(MouseDown, first) && tabs.handleEvent({.type = KeyEscape}));
  check(!mouse(MouseUp, first) && barActions == 0);
  check(mouse(MouseDown, trailing) && mouse(MouseUp, trailing) && actions == 1 && tabs.currentIndex() == 0);
  check(mouse(MouseDown, first) && mouse(MouseUp, first) && barActions == 1);
  tabs.setLayoutDirection(glacier::LayoutDirection::RightToLeft);
  const auto expected = glacier::visualRect(leading, tabs.geometry(), true);
  check(std::abs(tabs.tabButtonRect(1, Leading).x - expected.x) < .01F);
  check(tabs.barButtonRect(Trailing) == glacier::visualRect(last, tabs.geometry(), true));
  const auto mirrored = tabs.tabButtonRect(1, Trailing);
  check(mouse(MouseDown, mirrored) && mouse(MouseUp, mirrored) && actions == 2);
  tabs.setMouseNavigationEnabled(true);
  check(mouse(MouseDown, tabs.tabRect(0), 5) && tabs.currentIndex() == 1);
  check(mouse(MouseDown, tabs.tabRect(1), 4) && tabs.currentIndex() == 0);
  tabs.setEnabled(false);
  check(!mouse(MouseDown, mirrored) && !mouse(MouseDown, tabs.tabRect(0), 5) && tabs.currentIndex() == 0);
  tabs.setEnabled(true);
  tabs.moveTab(1, 0);
  check(tabs.tabButtonText(0, Leading) == "Pin" && tabs.tabButtonText(1, Leading).empty());
  tabs.setGeometry({.width = 120, .height = 90});
  check(tabs.barButtonRect(Trailing).right() <= tabs.addButtonRect().x);
  check(tabs.tabAt(rectCenter(tabs.barButtonRect(Leading))) == -1);
  tabs.setTabButton(0, Leading, {});
  tabs.setBarButton(Trailing, {});
  check(tabs.tabButtonRect(0, Leading) == glacier::Rect{} && tabs.barButtonRect(Trailing) == glacier::Rect{});
}

void checkFocusedTabs() {
  using enum glacier::render::InputEventType;
  glacier::TabWidget tabs;
  tabs.addTab("Actors");
  tabs.addTab("Classes");
  tabs.addTab("Skills");
  glacier::FocusChain focus(tabs);
  check(focus.handleEvent({.type = KeyTab}) && tabs.isFocused());
  check(focus.handleEvent({.type = KeyRight}) && tabs.currentIndex() == 1);
  check(!focus.handleEvent({.type = KeyDown}) && tabs.currentIndex() == 1);
  check(!focus.handleEvent({.type = KeyUp}) && tabs.currentIndex() == 1);
  check(focus.handleEvent({.type = KeyLeft}) && tabs.currentIndex() == 0);
  tabs.setMovable(true);
  check(focus.handleEvent({.type = KeyRight, .control = true}) && tabs.tabText(1) == "Actors");
  check(!focus.handleEvent({.type = KeyDelete, .control = true}));
  tabs.setTabsClosable(true);
  int requested = -1;
  tabs.tabCloseRequested.connect([&](int index) {
    requested = index;
  });

  check(focus.handleEvent({.type = KeyDelete, .control = true}) && requested == 1);
  check(focus.handleEvent({.type = KeyEnd}) && tabs.currentIndex() == 2);
  check(focus.handleEvent({.type = KeyHome}) && tabs.currentIndex() == 0);
}

void checkDirection() {
  using enum glacier::render::InputEventType;
  using glacier::util::rectCenter;
  glacier::TabWidget tabs;
  tabs.setGeometry({.x = 31, .y = 40, .width = 530, .height = 165});
  tabs.addTab("General");
  tabs.addTab("Window");
  tabs.addTab("Runtime");
  tabs.addTab("JSON");
  tabs.setLayoutDirection(glacier::LayoutDirection::RightToLeft);
  check(tabs.tabRect(0).x > tabs.tabRect(1).x);
  check(tabs.tabAt(rectCenter(tabs.tabRect(0))) == 0);
  tabs.setLayoutDirection(glacier::LayoutDirection::LeftToRight);
  check(tabs.tabRect(0).x < tabs.tabRect(1).x);

  tabs.setMovable(true);
  tabs.setTabsClosable(true);
  tabs.setAddButtonVisible(true);
  tabs.setScrollButtonsVisible(true);
  const auto add = tabs.addButtonRect();
  const auto forward = tabs.scrollButtonRect(true);
  tabs.setLayoutDirection(glacier::LayoutDirection::RightToLeft);
  check(tabs.addButtonRect() == glacier::visualRect(add, tabs.geometry(), true));
  check(tabs.scrollButtonRect(false) == glacier::visualRect(forward, tabs.geometry(), true));
  check(tabs.tabAt(rectCenter(tabs.addButtonRect())) == -1);
  check(tabs.tabCloseRect(0).right() < rectCenter(tabs.tabRect(0)).x);
  int additions{};
  int closed = -1;
  tabs.tabAddRequested.connect([&] {
    ++additions;
  });
  tabs.tabCloseRequested.connect([&](int index) {
    closed = index;
  });

  const auto mouse = [&](glacier::render::InputEventType type, glacier::Rect rect) {
    const auto point = rectCenter(rect);
    return tabs.handleEvent({.type = type, .x = point.x, .y = point.y, .button = 1});
  };

  check(mouse(MouseDown, tabs.addButtonRect()));
  check(mouse(MouseUp, tabs.addButtonRect()) && additions == 1);
  check(mouse(MouseDown, tabs.tabCloseRect(0)));
  check(mouse(MouseUp, tabs.tabCloseRect(0)) && closed == 0);
  check(tabs.handleEvent({.type = KeyLeft}) && tabs.currentIndex() == 1);
  check(tabs.handleEvent({.type = KeyRight, .control = true}) && tabs.currentIndex() == 0 && tabs.tabText(0) == "Window");
  check(mouse(MouseDown, tabs.tabRect(0)));
  check(mouse(MouseMove, tabs.tabRect(2)));
  check(mouse(MouseUp, tabs.tabRect(2)) && tabs.tabText(2) == "Window");

  tabs.setGeometry({.x = 31, .y = 40, .width = 240, .height = 165});
  check(tabs.handleEvent({.type = KeyHome}) && tabs.currentIndex() == 0);
  check(mouse(MouseDown, tabs.scrollButtonRect(false)) && tabs.tabRect(0).right() > tabs.geometry().right());
  check(mouse(MouseDown, tabs.scrollButtonRect(true)) && tabs.tabRect(0).right() == tabs.geometry().right());
  check(tabs.handleEvent({.type = KeyEnd}) && tabs.currentIndex() == 3);
  check(tabs.tabAt(rectCenter(tabs.tabRect(3))) == 3);
}
} // namespace

int main() {
  checkSideButtons();
  checkDirection();
  checkFocusedTabs();
  using enum glacier::render::InputEventType;
  glacier::Widget actors;
  glacier::Widget classes;
  glacier::Widget skills;
  glacier::TabWidget tabs;
  tabs.setGeometry({.x = 10, .y = 20, .width = 500, .height = 220});
  check(tabs.addTab(&actors, "A") == 0 && tabs.addTab(&classes, "B") == 1 && tabs.addTab(&skills, "C") == 2);
  check(!tabs.isMovable() && !tabs.isTabClosable(0) && actors.isVisible() && !classes.isVisible());
  tabs.setTabsClosable(true);
  tabs.setTabClosable(1, false);
  tabs.setMovable(true);
  std::string events;
  tabs.tabMoved.connect([&](int, int) {
    events += 'm';
  });

  tabs.currentChanged.connect([&](int) {
    events += 'c';
  });

  tabs.moveTab(0, 2);
  check(events == "mc" && tabs.currentIndex() == 2 && tabs.page(2) == &actors && actors.isVisible() && !tabs.isTabClosable(0));
  const auto mouse = [&](glacier::render::InputEventType kind, glacier::Rect rect) {
    return tabs.handleEvent({.type = kind, .x = rect.x + (rect.width * .5f), .y = rect.y + (rect.height * .5f), .button = 1});
  };

  check(mouse(MouseDown, tabs.tabRect(2)));
  check(mouse(MouseMove, tabs.tabRect(0)));
  check(mouse(MouseUp, tabs.tabRect(0)));
  check(tabs.page(0) == &actors && tabs.currentIndex() == 0 && tabs.tabText(1) == "B");
  check(mouse(MouseDown, tabs.tabRect(0)));
  check(mouse(MouseMove, tabs.tabRect(2)));
  check(tabs.handleEvent({.type = KeyEscape}));
  check(!mouse(MouseUp, tabs.tabRect(2)) && tabs.page(0) == &actors);
  int request = -1;
  tabs.tabCloseRequested.connect([&](int index) {
    request = index;
  });

  check(mouse(MouseDown, tabs.tabCloseRect(2)));
  check(mouse(MouseUp, tabs.tabRect(0)) && request == -1);
  check(mouse(MouseDown, tabs.tabCloseRect(2)));
  check(mouse(MouseUp, tabs.tabCloseRect(2)) && request == 2 && tabs.count() == 3);
  check(tabs.handleEvent({.type = KeyRight, .control = true}) && tabs.page(1) == &actors && tabs.currentIndex() == 1);
  check(tabs.handleEvent({.type = KeyDelete, .control = true}) && request == 1);
  tabs.removeTab(0);
  check(tabs.currentIndex() == 0 && tabs.page(0) == &actors);
  tabs.removeTab(0);
  check(!actors.isVisible() && skills.isVisible() && tabs.currentIndex() == 0);
  tabs.removeTab(0);
  check(!skills.isVisible() && tabs.currentIndex() == -1);
  tabs.setGeometry({.x = 5, .y = 10, .width = 240, .height = 32});
  check(!tabs.scrollButtonsVisible() && !tabs.addButtonVisible());
  check(tabs.addButtonRect().width == 0.F && tabs.scrollButtonRect(false).width == 0.F);
  tabs.setAddButtonVisible(true);
  int additions = 0;
  tabs.tabAddRequested.connect([&] {
    ++additions;
  });

  check(mouse(MouseDown, tabs.addButtonRect()));
  check(mouse(MouseUp, {.x = 10, .y = 12, .width = 10, .height = 10}) && additions == 0);
  check(mouse(MouseDown, tabs.addButtonRect()));
  check(mouse(MouseUp, tabs.addButtonRect()) && additions == 1 && tabs.count() == 0);
  for (int index = 0; index < 12; ++index) {
    check(tabs.addTab("Page") == index);
  }

  tabs.setScrollButtonsVisible(true);
  check(tabs.scrollButtonRect(true).right() <= tabs.addButtonRect().x);
  check(mouse(MouseDown, tabs.scrollButtonRect(true)) && tabs.tabRect(0).x < tabs.geometry().x && tabs.currentIndex() == 0);
  check(mouse(MouseDown, tabs.scrollButtonRect(false)) && tabs.tabRect(0).x == tabs.geometry().x);
  tabs.setAddButtonVisible(false);
  check(tabs.scrollButtonsVisible() && tabs.addButtonRect().width == 0.F);
  tabs.setCurrentIndex(11);
  check(tabs.tabAt(tabs.tabRect(11).pos() + glacier::Vec2{.x = 10, .y = 10}) == 11);
  check(tabs.handleEvent({.type = KeyHome}) && tabs.tabAt({.x = 10, .y = 15}) == 0);
  tabs.tabCloseRequested.connect([&](int index) {
    tabs.removeTab(index);
  });

  check(mouse(MouseDown, tabs.tabCloseRect(0)));
  check(mouse(MouseUp, tabs.tabCloseRect(0)) && tabs.count() == 11);
}
