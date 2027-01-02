#pragma once

#include "glacier/util/Utilities.hpp"
#include <limits>
#include <vector>

namespace glacier::detail {
struct ConnectionEndpoint {
  Rect bounds;
  bool round = false;

  [[nodiscard]] Vec2 onEdge(Vec2 point) const {
    if (!round) {
      return point;
    }

    const auto center = util::rectCenter(bounds);
    const auto offset = point - center;
    return center + util::mul(offset, bounds.width * .5f * util::invLength(offset));
  }

  [[nodiscard]] bool contains(Vec2 point) const {
    if (!round) {
      return bounds.contains(point);
    }

    return bounds.width > 0 && util::lengthSqr(point - util::rectCenter(bounds)) <= bounds.width * bounds.width * .25f;
  }
};

struct ConnectionPath {
  Vec2 start;
  Vec2 first;
  Vec2 second;
  Vec2 end;
  Vec2 arrowBack;

  template <class Visitor>
  void sample(float step, Visitor visitor) const {
    const auto length = util::length(first - start) + util::length(second - first) + util::length(end - second);
    const auto steps = static_cast<int>(util::clamp(length / step, 4.F, 1024.F));
    for (int i = 0; i <= steps; ++i) {
      const float progress = static_cast<float>(i) / static_cast<float>(steps);
      const float remaining = 1 - progress;
      const auto point = util::mul(start, remaining * remaining * remaining) + util::mul(first, 3 * remaining * remaining * progress) + util::mul(second, 3 * remaining * progress * progress) +
                         util::mul(end, progress * progress * progress);
      if (!visitor(point)) {
        break;
      }
    }
  }

  Vec2 midpoint() const {
    return {(start.x + 3 * (first.x + second.x) + end.x) / 8, (start.y + 3 * (first.y + second.y) + end.y) / 8};
  }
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
    const auto control = [&](Vec2 point) {
      return across ? Vec2{point.x, outside} : Vec2{outside, point.y};
    };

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

struct RoutedConnection {
  ConnectionPath path;
  Rect badge{};
};

// Built once per paint. Store occupied pixels at reduced resolution so the
// number of probes per candidate does not grow with the number of links.
class ConnectionRouter {
public:
  explicit ConnectionRouter(Rect canvas)
  : m_canvas(canvas)
  , m_step(util::max(4.f, util::max(canvas.width, canvas.height) / 512))
  , m_width(1 + int(canvas.width / m_step))
  , m_height(1 + int(canvas.height / m_step)) {}

  void reserveEndpoint(ConnectionEndpoint endpoint) {
    const auto r = endpoint.bounds;
    if (!endpoint.round) {
      reserveWidget(r);
      return;
    }

    const auto center = util::rectCenter(r);
    const float radius = r.width * .5f - m_step;
    if (radius <= 0) {
      return;
    }

    for (int y = row(r.y); y <= row(r.bottom()); ++y) {
      const float top = m_canvas.y + (y + .5f) * m_step;
      const float dy = top - center.y;
      if (std::abs(dy) >= radius) {
        continue;
      }

      const float span = std::sqrt(radius * radius - dy * dy);
      mark({center.x - span, top, 2 * span, 0});
    }
  }

  void reserveWidget(Rect r) {
    if (r.width > 2 * m_step && r.height > 2 * m_step) {
      mark(r.inset(Margins::uniform(m_step)));
    }
  }

  RoutedConnection route(Rect from, Rect to, size_t index, size_t count, float labelWidth) {
    return routeEndpoints({from}, {to}, index, count, labelWidth);
  }

  RoutedConnection routeEndpoints(ConnectionEndpoint sender, ConnectionEndpoint receiver, size_t index, size_t count, float labelWidth) {
    const Rect from = sender.bounds;
    const Rect to = receiver.bounds;
    const auto direct = connectionPath(from, to, m_canvas, index, count);
    if (std::abs(direct.end.x - direct.start.x) <= labelWidth + 22) {
      labelWidth = 0;
    }

    RoutedConnection best{direct};
    auto score = std::numeric_limits<int>::max();
    const auto consider = [&](ConnectionPath path) {
      // Project each lane independently, including detours and drag previews.
      if (sender.round) {
        path.start = sender.onEdge(path.start);
      }

      if (receiver.round) {
        path.end = receiver.onEdge(path.end);
        const auto tangent = path.second - path.end;
        if (util::lengthSqr(tangent) > .001f) {
          path.arrowBack = util::mul(tangent, util::invLength(tangent));
        }
      }

      int cost = 0;
      path.sample(m_step, [&](Vec2 point) {
        if (!m_canvas.contains(point)) {
          cost += 8;
        } else if (occupied(point)) {
          ++cost;
        }

        return cost < score;
      });

      if (cost >= score) {
        return false;
      }

      Rect badge{};
      if (labelWidth > 0) {
        const auto center = path.midpoint();
        const Rect r{center.x - labelWidth / 2, center.y - 12, labelWidth, 24};
        if (m_canvas.contains(r.pos()) && m_canvas.contains({r.right(), r.bottom()}) && vacant(r)) {
          badge = r;
        } else {
          ++cost;
        }
      }

      if (cost < score) {
        score = cost;
        best = {path, badge};
      }

      return score == 0;
    };

    if (!consider(direct)) {
      // Try progressively wider curves above and below, then left and right.
      // Rotate the local axes for vertical routes. Flare the distant end out
      // to pass around a crossing wire, even when its endpoints are aligned.
      const bool horizontal = std::abs(direct.start.x - direct.end.x) >= std::abs(direct.start.y - direct.end.y);
      for (const auto across : {horizontal, !horizontal}) {
        const auto axes = [=](Vec2 p) {
          return across ? p : Vec2{p.y, p.x};
        };

        for (float reach : {32.f, 64.f, 112.f, 176.f, 256.f, 384.f}) {
          for (float side : {-1.f, 1.f}) {
            const auto anchor = [&](Rect r) {
              const auto center = axes(util::rectCenter(r));
              return Vec2{center.x, center.y + side * (across ? r.height : r.width) / 2};
            };

            const auto a = anchor(from);
            const auto b = anchor(to);
            const float outside = (side < 0 ? util::min(a.y, b.y) : util::max(a.y, b.y)) + side * reach;
            const float sign = a.x < b.x ? 1.f : -1.f;
            const float spread = util::min(std::abs(a.x - b.x) * .8f, std::abs(a.y - b.y) * 1.25f);
            const Vec2 first{a.x - (side * (a.y - b.y) < 0 ? sign * spread : 0), outside};
            const Vec2 second{b.x + (side * (b.y - a.y) < 0 ? sign * spread : 0), outside};
            const auto back = second - b;
            if (consider({axes(a), axes(first), axes(second), axes(b), axes(util::mul(back, util::invLength(back)))})) {
              break;
            }
          }

          if (!score) {
            break;
          }
        }

        if (!score) {
          break;
        }
      }
    }

    best.path.sample(m_step, [&](Vec2 point) {
      mark({point.x - 6, point.y - 6, 12, 12});
      return true;
    });

    if (best.badge.width) {
      mark({best.badge.x - 3, best.badge.y - 3, best.badge.width + 6, best.badge.height + 6});
    }

    const auto head = best.path.end + util::mul(best.path.arrowBack, 4);
    mark({head.x - 7, head.y - 7, 14, 14});
    return best;
  }

private:
  int column(float x) const {
    return util::clamp(int((x - m_canvas.x) / m_step), 0, m_width - 1);
  }

  int row(float y) const {
    return util::clamp(int((y - m_canvas.y) / m_step), 0, m_height - 1);
  }

  bool occupied(Vec2 p) const {
    return !m_cells.empty() && m_cells[row(p.y) * m_width + column(p.x)];
  }

  bool vacant(Rect r) const {
    if (m_cells.empty()) {
      return true;
    }

    for (int y = row(r.y); y <= row(r.bottom()); ++y) {
      for (int x = column(r.x); x <= column(r.right()); ++x) {
        if (m_cells[y * m_width + x]) {
          return false;
        }
      }
    }

    return true;
  }

  void mark(Rect r) {
    if (m_cells.empty()) {
      m_cells.resize(m_width * m_height);
    }

    for (int y = row(r.y); y <= row(r.bottom()); ++y) {
      std::fill(m_cells.begin() + y * m_width + column(r.x), m_cells.begin() + y * m_width + column(r.right()) + 1, 1);
    }
  }

  Rect m_canvas;
  float m_step;
  int m_width;
  int m_height;
  std::vector<uint8_t> m_cells;
};
} // namespace glacier::detail
