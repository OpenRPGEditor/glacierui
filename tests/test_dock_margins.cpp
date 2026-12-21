#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/dock/DockWidget.hpp"

#include <cstdlib>

int main() {
  glacier::dock::DockWidget dock("Map");
  constexpr glacier::Rect bounds{.x = 12, .y = 8, .width = 120, .height = 90};
  constexpr auto padding = glacier::StyleMetrics{}.framePaddingY;
  const auto body = dock.contentRectFor(bounds);
  if (dock.contentMargins() != glacier::Margins::uniform(padding) || body.x != bounds.x + padding || body.y != dock.headerRect(bounds).bottom() + padding) {
    return EXIT_FAILURE;
  }

  dock.setContentMargins({.left = padding, .top = -1, .bottom = padding});
  const auto flush = dock.contentRectFor(bounds);
  if (flush.x != body.x || flush.bottom() != body.bottom() || flush.right() != bounds.right() || flush.y != dock.headerRect(bounds).bottom()) {
    return EXIT_FAILURE;
  }

  const auto tiny = dock.contentRectFor({.width = 2, .height = 2});
  if (tiny.width != 0 || tiny.height != 0) {
    return EXIT_FAILURE;
  }

  return EXIT_SUCCESS;
}
