#pragma once

#include "glacier/util/Utilities.hpp"

namespace glacier::detail {
struct ConnectionPath {
  Vec2 start;
  Vec2 first;
  Vec2 second;
  Vec2 end;
  Vec2 arrowBack;

  Vec2 midpoint() const { return {(start.x + 3 * (first.x + second.x) + end.x) / 8, (start.y + 3 * (first.y + second.y) + end.y) / 8}; }
};

inline ConnectionPath connectionPath(Rect from, Rect to, Rect canvas, size_t index, size_t count) {
  auto a = util::rectCenter(from);
  auto b = util::rectCenter(to);
  const bool across = from.right() <= to.x || to.right() <= from.x;
  const float sign = (across ? a.x < b.x : a.y < b.y) ? 1.f : -1.f;
  const float gap = across ? util::max(to.x - from.right(), from.x - to.right()) : util::max(to.y - from.bottom(), from.y - to.bottom());

  // Adjacent controls leave no room for two arrowheads. Wrap the links around
  // their outer edges, sharing one side if the other would be clipped.
  if (count > 1 && gap < 20) {
    const float low = across ? util::min(from.y, to.y) - canvas.y : util::min(from.x, to.x) - canvas.x;
    const float high = across ? canvas.bottom() - util::max(from.bottom(), to.bottom()) : canvas.right() - util::max(from.right(), to.right());
    const bool both = util::min(low, high) >= 28;
    const float side = (both ? index % 2 == 0 : low > high) ? -1.f : 1.f;
    const auto rank = both ? index / 2 : index;
    const auto perSide = both ? (count + 1 - index % 2) / 2 : count;
    const float reach = 32 + 24 * rank;
    const float span = across ? util::min(from.width, to.width) : util::min(from.height, to.height);
    const float shift = (float(rank) - (float(perSide) - 1) / 2) * util::clamp((span - 10) / float(perSide), 0.f, 14.f);
    const auto edge = [&](Rect r, float direction) {
      auto center = util::rectCenter(r);
      return center + (across ? Vec2{direction * shift, side * r.height / 2} : Vec2{side * r.width / 2, direction * shift});
    };
    a = edge(from, -sign);
    b = edge(to, sign);
    const float outside = (across ? (side < 0 ? util::min(a.y, b.y) : util::max(a.y, b.y)) : (side < 0 ? util::min(a.x, b.x) : util::max(a.x, b.x))) + side * reach;
    const auto control = [&](Vec2 point) { return across ? Vec2{point.x, outside} : Vec2{outside, point.y}; };
    return {a, control(a), control(b), b, across ? Vec2{0, side} : Vec2{side, 0}};
  }

  // Use a screen-space offset so reversing sender and receiver never cancels it.
  const float lane = float(index) - (float(count) - 1) / 2;
  const float span = across ? util::min(from.height, to.height) : util::min(from.width, to.width);
  const float step = count > 1 ? util::clamp((span - 10) / float(count - 1), 0.f, 16.f) : 0;
  const float offset = lane * step;
  a = a + (across ? Vec2{sign * from.width / 2, offset} : Vec2{offset, sign * from.height / 2});
  b = b + (across ? Vec2{-sign * to.width / 2, offset} : Vec2{offset, -sign * to.height / 2});
  const auto delta = across ? Vec2{(b.x - a.x) / 2, 0} : Vec2{0, (b.y - a.y) / 2};
  const float spacing = util::clamp(gap / 3, step, 32.f);
  const float bend = lane * (spacing - step) * 4 / 3;
  const auto lift = across ? Vec2{0, bend} : Vec2{bend, 0};
  return {a, a + delta + lift, b - delta + lift, b, across ? Vec2{-sign, 0} : Vec2{0, -sign}};
}
} // namespace glacier::detail
