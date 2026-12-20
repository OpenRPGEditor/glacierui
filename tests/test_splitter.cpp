#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/containers/Splitter.hpp"

#include <cassert>

namespace {
void exercise(glacier::Orientation orientation) {
  glacier::Widget first;
  glacier::Widget second;
  glacier::Splitter splitter(orientation);
  splitter.setWidgets(&first, &second);
  splitter.setGeometry({8, 12, 410, 410});
  splitter.setRatio(.25f);

  const bool horizontal = orientation == glacier::Orientation::Horizontal;
  const auto extent = [&](const glacier::Widget& pane) {
    return horizontal ? pane.geometry().width : pane.geometry().height;
  };

  assert(extent(first) == 100);
  const auto click = [&](glacier::Splitter::Side side) {
    assert(splitter.handleMouseDown(glacier::util::rectCenter(splitter.gripRect(side))));
    assert(!splitter.isDragging());
    splitter.handleMouseUp();
  };

  click(glacier::Splitter::Side::First);
  assert(!first.isVisible() && extent(first) == 0 && extent(second) == 400);
  splitter.setGeometry({8, 12, 610, 610});
  click(glacier::Splitter::Side::First);
  assert(first.isVisible() && extent(first) == 150);
  click(glacier::Splitter::Side::Second);
  assert(!second.isVisible() && extent(first) == 600);
  splitter.setCollapsed(glacier::Splitter::Side::First);
  assert(second.isVisible() && !first.isVisible());
  splitter.restore();
  assert(first.isVisible() && second.isVisible() && extent(first) == 150);

  glacier::Vec2 point = glacier::util::rectCenter(splitter.handleRect());
  assert(splitter.handleMouseDown(point) && splitter.isDragging());
  (horizontal ? point.x : point.y) += 150;
  assert(splitter.handleMouseMove(point));
  splitter.handleMouseUp();
  assert(extent(first) == 300 && extent(second) == 300);
  second.setVisible(false);
  splitter.setCollapsed(glacier::Splitter::Side::Second);
  splitter.restore();
  assert(!second.isVisible());
  splitter.setGeometry({0, 0, 4, 4});
  assert(extent(first) == 0 && extent(second) == 0);
  assert(splitter.handleRect().right() <= 4 && splitter.handleRect().bottom() <= 4);
}
} // namespace

int main() {
  exercise(glacier::Orientation::Horizontal);
  exercise(glacier::Orientation::Vertical);
}
