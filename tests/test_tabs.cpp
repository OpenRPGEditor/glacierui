#include "glacier/widgets/containers/TabWidget.hpp"
#include <cstdio>
#include <cstdlib>
#include <source_location>

namespace {
void check(bool ok, std::source_location line = std::source_location::current()) {
  if (!ok) {
    std::fprintf(stderr, "Tab check failed on line %u\n", line.line());
    std::exit(EXIT_FAILURE);
  }
}
} // namespace

int main() {
  using enum glacier::render::InputEventType;
  glacier::Widget a;
  glacier::Widget b;
  glacier::Widget c;
  glacier::TabWidget tabs;
  tabs.setGeometry({10, 20, 500, 220});
  check(tabs.addTab(&a, "A") == 0 && tabs.addTab(&b, "B") == 1 && tabs.addTab(&c, "C") == 2);
  check(!tabs.isMovable() && !tabs.isTabClosable(0) && a.isVisible() && !b.isVisible());
  tabs.setTabsClosable(true);
  tabs.setTabClosable(1, false);
  tabs.setMovable(true);
  std::string events;
  tabs.tabMoved.connect([&](int, int) {
    events += "m";
  });

  tabs.currentChanged.connect([&](int) {
    events += "c";
  });

  tabs.moveTab(0, 2);
  check(events == "mc" && tabs.currentIndex() == 2 && tabs.page(2) == &a && a.isVisible() && !tabs.isTabClosable(0));
  auto mouse = [&](glacier::render::InputEventType kind, glacier::Rect r) {
    return tabs.handleEvent({.type = kind, .x = r.x + r.width * .5f, .y = r.y + r.height * .5f, .button = 1});
  };

  check(mouse(MouseDown, tabs.tabRect(2)));
  check(mouse(MouseMove, tabs.tabRect(0)));
  check(mouse(MouseUp, tabs.tabRect(0)));
  check(tabs.page(0) == &a && tabs.currentIndex() == 0 && tabs.tabText(1) == "B");
  check(mouse(MouseDown, tabs.tabRect(0)));
  check(mouse(MouseMove, tabs.tabRect(2)));
  check(tabs.handleEvent({.type = KeyEscape}));
  check(!mouse(MouseUp, tabs.tabRect(2)) && tabs.page(0) == &a);
  int request = -1;
  tabs.tabCloseRequested.connect([&](int i) {
    request = i;
  });

  check(mouse(MouseDown, tabs.tabCloseRect(2)));
  check(mouse(MouseUp, tabs.tabRect(0)) && request == -1);
  check(mouse(MouseDown, tabs.tabCloseRect(2)));
  check(mouse(MouseUp, tabs.tabCloseRect(2)) && request == 2 && tabs.count() == 3);
  check(tabs.handleEvent({.type = KeyRight, .control = true}) && tabs.page(1) == &a && tabs.currentIndex() == 1);
  check(tabs.handleEvent({.type = KeyDelete, .control = true}) && request == 1);
  tabs.removeTab(0);
  check(tabs.currentIndex() == 0 && tabs.page(0) == &a);
  tabs.removeTab(0);
  check(!a.isVisible() && c.isVisible() && tabs.currentIndex() == 0);
  tabs.removeTab(0);
  check(!c.isVisible() && tabs.currentIndex() == -1);
  tabs.setGeometry({5, 10, 240, 32});
  check(!tabs.scrollButtonsVisible() && !tabs.addButtonVisible());
  check(!tabs.addButtonRect().width && !tabs.scrollButtonRect(false).width);
  tabs.setAddButtonVisible(true);
  int additions = 0;
  tabs.tabAddRequested.connect([&] {
    ++additions;
  });

  check(mouse(MouseDown, tabs.addButtonRect()));
  check(mouse(MouseUp, {10, 12, 10, 10}) && additions == 0);
  check(mouse(MouseDown, tabs.addButtonRect()));
  check(mouse(MouseUp, tabs.addButtonRect()) && additions == 1 && tabs.count() == 0);
  for (int i = 0; i < 12; ++i) {
    check(tabs.addTab("Page") == i);
  }

  tabs.setScrollButtonsVisible(true);
  check(tabs.scrollButtonRect(true).right() <= tabs.addButtonRect().x);
  check(mouse(MouseDown, tabs.scrollButtonRect(true)) && tabs.tabRect(0).x < tabs.geometry().x && tabs.currentIndex() == 0);
  check(mouse(MouseDown, tabs.scrollButtonRect(false)) && tabs.tabRect(0).x == tabs.geometry().x);
  tabs.setAddButtonVisible(false);
  check(tabs.scrollButtonsVisible() && !tabs.addButtonRect().width);
  tabs.setCurrentIndex(11);
  check(tabs.tabAt(tabs.tabRect(11).pos() + glacier::Vec2{10, 10}) == 11);
  check(tabs.handleEvent({.type = KeyHome}) && tabs.tabAt({10, 15}) == 0);
  tabs.tabCloseRequested.connect([&](int index) {
    tabs.removeTab(index);
  });

  check(mouse(MouseDown, tabs.tabCloseRect(0)));
  check(mouse(MouseUp, tabs.tabCloseRect(0)) && tabs.count() == 11);
}
