#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/containers/Splitter.hpp"

#include <cassert>

using namespace glacier;

namespace {
void exercise(Orientation orientation) {
  Widget first;
  Widget second;
  Splitter splitter(orientation);
  splitter.setWidgets(&first, &second);
  splitter.setGeometry({8, 12, 410, 410});
  splitter.setRatio(.25f);

  const bool horizontal = orientation == Orientation::Horizontal;
  const auto extent = [&](const Widget& pane) { return horizontal ? pane.geometry().width : pane.geometry().height; };
  assert(extent(first) == 100);
  const auto click = [&](Splitter::Side side) {
    assert(splitter.handleMouseDown(util::rectCenter(splitter.gripRect(side))));
    assert(!splitter.isDragging());
    splitter.handleMouseUp();
  };
  click(Splitter::Side::First);
  assert(!first.isVisible() && extent(first) == 0 && extent(second) == 400);
  splitter.setGeometry({8, 12, 610, 610});
  click(Splitter::Side::First);
  assert(first.isVisible() && extent(first) == 150);
  click(Splitter::Side::Second);
  assert(!second.isVisible() && extent(first) == 600);
  splitter.setCollapsed(Splitter::Side::First);
  assert(second.isVisible() && !first.isVisible());
  splitter.restore();
  assert(first.isVisible() && second.isVisible() && extent(first) == 150);

  Vec2 point = util::rectCenter(splitter.handleRect());
  assert(splitter.handleMouseDown(point) && splitter.isDragging());
  (horizontal ? point.x : point.y) += 150;
  assert(splitter.handleMouseMove(point));
  splitter.handleMouseUp();
  assert(extent(first) == 300 && extent(second) == 300);
  second.setVisible(false);
  splitter.setCollapsed(Splitter::Side::Second);
  splitter.restore();
  assert(!second.isVisible());
  splitter.setGeometry({0, 0, 4, 4});
  assert(extent(first) == 0 && extent(second) == 0);
  assert(splitter.handleRect().right() <= 4 && splitter.handleRect().bottom() <= 4);
}
} // namespace

int main() {
  exercise(Orientation::Horizontal);
  exercise(Orientation::Vertical);
}
