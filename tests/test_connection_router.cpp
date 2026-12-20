#include "../src/widgets/containers/ConnectionPath.hpp"

#include <cassert>

namespace {
using namespace glacier;
using namespace glacier::detail;

Vec2 point(const ConnectionPath& path, float t) {
  const auto a = util::lerpVec2(path.start, path.first, t);
  const auto b = util::lerpVec2(path.first, path.second, t);
  const auto c = util::lerpVec2(path.second, path.end, t);
  return util::lerpVec2(util::lerpVec2(a, b, t), util::lerpVec2(b, c, t), t);
}

void checkClearance(const RoutedConnection& first, const RoutedConnection& second, Rect canvas) {
  assert(first.badge.width > 0);
  for (int i = 0; i <= 128; ++i) {
    const auto a = point(second.path, i / 128.f);
    assert(canvas.contains(a));
    assert(!first.badge.contains(a));
    for (int j = 0; j <= 128; ++j) {
      const auto b = point(first.path, j / 128.f);
      assert(util::lengthSqr(a - b) > 16);
      assert(!second.badge.contains(b));
    }
  }
}
} // namespace

int main() {
  constexpr Rect canvas{0, 0, 900, 640};
  {
    ConnectionRouter router(canvas);
    const ConnectionEndpoint dial{{120, 100, 72, 72}, true};
    const ConnectionEndpoint box{{510, 142, 118, 32}};
    assert(dial.contains({156, 136}));
    assert(!dial.contains({121, 101}));
    router.reserveEndpoint(dial);
    router.reserveEndpoint(box);
    const auto first = router.routeEndpoints(dial, box, 0, 2, 0);
    const auto second = router.routeEndpoints(box, dial, 1, 2, 0);
    const auto center = util::rectCenter(dial.bounds);
    assert(std::abs(util::length(first.path.start - center) - 36) < .001f);
    assert(std::abs(util::length(second.path.end - center) - 36) < .001f);
    assert(util::length(first.path.start - second.path.end) > 8);
    for (int i = 1; i < 100; ++i) {
      assert(!dial.contains(point(first.path, i * .01f)));
      assert(!dial.contains(point(second.path, i * .01f)));
    }
  }
  constexpr Rect volume{80, 82, 80, 80};
  constexpr Rect volumeBox{644, 380, 124, 32};
  constexpr Rect pan{80, 356, 80, 80};
  constexpr Rect panBox{644, 106, 124, 32};
  auto crossing = [&](Rect target, float labelWidth) {
    ConnectionRouter router(canvas);
    for (auto r : {volume, volumeBox, pan, panBox})
      router.reserveWidget(r);
    const auto first = router.route(volume, volumeBox, 0, 1, 190);
    const auto next = router.route(pan, target, 0, 1, labelWidth);
    checkClearance(first, next, canvas);
    assert(next.badge.width == labelWidth);
    assert(util::dot(next.path.second - next.path.end, next.path.arrowBack) > 0);
    for (int i = 0; i <= 128; ++i) {
      const auto p = point(next.path, i / 128.f);
      assert(!volume.contains(p) && !volumeBox.contains(p));
    }
    return next.path;
  };
  const auto preview = crossing(panBox, 148);
  const auto saved = crossing(panBox, 190);
  assert(preview.start == saved.start && preview.first == saved.first && preview.second == saved.second && preview.end == saved.end);
  const auto floating = crossing({706, 58, 0, 0}, 148);
  assert((floating.end == Vec2{706, 58}));
  ConnectionRouter aligned(canvas);
  const auto horizontal = aligned.route({204, 300, 60, 40}, {636, 300, 60, 40}, 0, 1, 132);
  const auto vertical = aligned.route({420, 100, 60, 40}, {420, 500, 60, 40}, 0, 1, 0);
  checkClearance(horizontal, vertical, canvas);
  ConnectionRouter reverse(canvas);
  const auto existing = reverse.route(volume, panBox, 0, 1, 190);
  const auto pending = reverse.route(panBox, volume, 0, 1, 148);
  checkClearance(existing, pending, canvas);
}
