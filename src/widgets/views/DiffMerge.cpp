#include "../core/ControlArrows.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/views/DiffView.hpp"
#include <algorithm>
#include <cmath>

namespace glacier {
namespace {
struct SyntaxColors {
  Color text, key, string, number, literal, punctuation;
};

// Use a strip of solid quads to join unequal spans. The cubic interpolation
// meets both line gutters horizontally, including insertions with no left span.
void bridge(render::Renderer& renderer, Rect a, Rect b, Color color) {
  constexpr int steps = 20;
  float x = a.right(), top = a.y, bottom = a.bottom();
  auto vertex = [packed = color.toABGR32()](float u, float v) {
    return render::Vertex2D{{u, v}, {}, packed};
  };

  const Image white;
  for (int i = 1; i <= steps; ++i) {
    const float t = float(i) / steps;
    const float f = t * t * (3 - 2 * t);
    const float u = util::lerp(a.right(), b.x, t), v = util::lerp(a.y, b.y, f), w = util::lerp(a.bottom(), b.bottom(), f);
    renderer.drawImageQuad({vertex(x, top), vertex(u, v), vertex(u, w), vertex(x, bottom)}, white);
    x = u;
    top = v;
    bottom = w;
  }
}

void drawJson(render::Renderer& renderer, Vec2 position, std::string_view line, const FontDescriptor& font, const SyntaxColors& syntax) {
  size_t i = 0;
  while (i < line.size()) {
    const size_t start = i;
    const auto ch = line[i++];
    Color color = syntax.text;
    if (ch == '"') {
      while (i < line.size()) {
        if (line[i] == '\\' && i + 1 < line.size()) {
          i += 2;
          continue;
        }

        if (line[i++] == '"') {
          break;
        }
      }

      auto next = line.find_first_not_of(" \t", i);
      color = next < line.size() && line[next] == ':' ? syntax.key : syntax.string;
    } else if ((ch >= '0' && ch <= '9') || ch == '-') {
      while (i < line.size() && std::string_view("0123456789.+-eE").contains(line[i])) {
        ++i;
      }

      color = syntax.number;
    } else if (ch >= 'a' && ch <= 'z') {
      while (i < line.size() && line[i] >= 'a' && line[i] <= 'z') {
        ++i;
      }

      color = syntax.literal;
    } else {
      color = syntax.punctuation;
      while (i < line.size() && std::string_view(" \t:,[{}]").contains(line[i])) {
        ++i;
      }
    }

    const auto token = line.substr(start, i - start);
    renderer.drawText(position, token, color, font);
    position.x += renderer.measureText(token, font).width;
  }
}
} // namespace

void DiffView::paintMerge(render::Renderer& renderer, const Theme& theme, const FontDescriptor& font) {
  using enum LineDiff::Side;
  const auto& palette = theme.palette;
  const auto view = m_viewport.view();
  if (view.width <= 0 || view.height <= 0) {
    return;
  }

  numberResult();
  const bool light = palette.base.r + palette.base.g + palette.base.b > 1.5f;
  const auto color = [light](uint32_t dark, uint32_t bright) {
    return Color::fromHex(light ? bright : dark);
  };

  const auto base = styled(theme, "DiffView", {.foreground = color(0xa9b7c6, 0x33373d), .background = color(0x2b2b2b, 0xfafafa), .border = color(0x414141, 0xcccccc)});
  const auto gutter = styled(theme, "DiffGutter", {.foreground = color(0x858585, 0x727780), .background = base.background, .border = base.border});
  const auto header = styled(theme, "DiffHeader", {.foreground = base.foreground, .background = color(0x313131, 0xf0f1f2), .border = base.border});
  const auto conflict = styled(theme, "DiffConflict", {.foreground = color(0x964f3b, 0xb95944), .background = color(0x352d2b, 0xffeeea), .border = color(0x45302b, 0xf7d0c7)});
  const auto resolved = styled(theme, "DiffResolved", {.foreground = color(0x68a577, 0x377944), .background = color(0x28332c, 0xe5f6e9), .border = color(0x2b4434, 0xc4e9c9)});
  const auto selection = styled(theme, "DiffSelection", {.foreground = base.foreground, .background = color(0x4f4f4f, 0xd0d5df), .border = header.border});
  const auto ink = [&](std::string_view name, uint32_t dark, uint32_t bright) {
    return styled(theme, name, {.foreground = color(dark, bright)}).foreground;
  };

  const SyntaxColors syntax{base.foreground,
                            ink("DiffKey", 0x9876aa, 0x81458b),
                            ink("DiffString", 0x769958, 0x28783b),
                            ink("DiffNumber", 0x6897bb, 0x235e9f),
                            ink("DiffLiteral", 0xcc7832, 0x9d4600),
                            ink("DiffPunctuation", 0xb48d6b, 0x663f26)};
  const float rail = bridgeWidth();
  const float width = (view.width - 2 * rail) / 3;
  const float row = m_lineHeight;
  const float top = geometry().y + 1;
  const float headerHeight = view.y - top;
  const float left = view.x + width, right = view.right() - width;
  const std::array<float, 3> start{view.x, left + rail, right};
  const std::array<float, 3> scroll{laneOffset(0), laneOffset(1), laneOffset(2)};
  const float pad = util::min(rail * .22f, 32.f);
  const float buttons = rail >= 40 ? 40.f : 0.f;
  renderer.drawRect(geometry(), base.background, base.border, 3, 1);
  renderer.pushClipRect(view);
  for (float x : {left, right - rail}) {
    renderer.drawRectFilled({x, view.y, rail, view.height}, gutter.background);
  }

  // Only consider changes whose projections intersect the visible interval.
  // Gaps in one pane have a hairline anchor on that side.
  int first = changeCount();
  for (int c = 0; c < 3; ++c) {
    first = util::min(first, firstChangeAt(view.y, c));
  }

  int last = first;
  for (; last < changeCount(); ++last) {
    const auto& change = m_diff.changes()[last];
    const auto& style = m_choices[last] ? resolved : conflict;
    std::array<Rect, 3> spans;
    bool below = true;
    for (int c = 0; c < 3; ++c) {
      const float y = view.y + row * m_offsets[change.first][c] - scroll[c];
      float height = row * (m_offsets[change.first + change.count][c] - m_offsets[change.first][c]);
      if (y < view.bottom()) {
        below = false;
      }

      spans[c] = {start[c], y, width, util::max(height, 2.f)};
    }

    if (below) {
      break;
    }

    for (int c = 0; c < 3; ++c) {
      renderer.drawRectFilled(spans[c], style.background);
      if (last == m_current) {
        renderer.drawRectFilled({spans[c].x, spans[c].y, 2, spans[c].height}, style.foreground);
      }
    }

    const Rect a{left, spans[0].y, rail - pad * 2, spans[0].height};
    const Rect b{left + rail - pad, spans[1].y, pad, spans[1].height};
    const Rect d{right - rail, spans[1].y, pad, spans[1].height};
    const Rect e{right - rail + 2 * pad, spans[2].y, rail - pad * 2, spans[2].height};
    for (auto segment : {a, b, d, e}) {
      renderer.drawRectFilled(segment, style.border);
    }

    bridge(renderer, a, b, style.border);
    bridge(renderer, d, e, style.border);
  }

  for (float x : {left, left + rail, right - rail, right}) {
    renderer.drawRectFilled({x, view.y, 1, view.height}, gutter.border);
  }

  for (int c = 0; c < 3; ++c) {
    const int firstLine = util::max(0, int(scroll[c] / row));
    const auto iterator = std::upper_bound(m_offsets.begin(), m_offsets.end(), firstLine, [&](int target, const auto& offsets) {
      return target < offsets[c];
    });

    const int begin = util::max(0, int(iterator - m_offsets.begin()) - 1);
    for (int i = begin; i < int(m_diff.rows().size()); ++i) {
      const auto& source = m_diff.rows()[i];
      int line = m_offsets[i][c];
      float y = view.y + row * line - scroll[c];
      if (y >= view.bottom()) {
        break;
      }

      if (m_offsets[i + 1][c] == line) {
        continue;
      }

      const Rect box{start[c], y, width, row};
      const bool fromRight = c == 2 || (c == 1 && resolution(source.change) == Right);
      const auto string = displayLine(m_diff.line(fromRight ? Right : Left, fromRight ? source.right : source.left));
      const auto number = std::to_string(line + 1);
      const auto extent = renderer.measureText(number, font);
      const auto baseline = util::centerTextInRect(box, extent).y;
      const std::array<float, 3> ends{left + buttons + util::min(m_gutter - 4, rail - buttons), start[1] - 5, right - buttons - 3};
      if (rail > buttons + extent.width + 6) {
        renderer.drawText({ends[c] - extent.width, baseline}, number, gutter.foreground, font);
      }

      renderer.pushClipRect(box);
      const Vec2 position{box.x + 6 - m_viewport.offset().x, baseline};
      // Emphasize just the changed token range, retaining full UTF-8 code points.
      if (source.change >= 0) {
        auto opposite = displayLine(m_diff.line(fromRight ? Left : Right, fromRight ? source.left : source.right));
        const size_t n = util::min(string.size(), opposite.size());
        size_t prefix = 0, suffix = 0;
        while (prefix < n && string[prefix] == opposite[prefix]) {
          ++prefix;
        }

        while (prefix > 0 && prefix < string.size() && (string[prefix] & 0xc0) == 0x80) {
          --prefix;
        }

        while (suffix < n - prefix && string[string.size() - suffix - 1] == opposite[opposite.size() - suffix - 1]) {
          ++suffix;
        }

        while (suffix > 0 && (string[string.size() - suffix] & 0xc0) == 0x80) {
          --suffix;
        }

        float x = position.x + renderer.measureText(std::string_view(string).substr(0, prefix), font).width;
        float span = renderer.measureText(std::string_view(string).substr(prefix, string.size() - prefix - suffix), font).width;
        if (span > 0) {
          renderer.drawRectFilled({x, box.y, span, row}, resolution(source.change) ? resolved.border : conflict.border);
        }
      }

      if (m_json) {
        drawJson(renderer, position, string, font, syntax);
      } else {
        renderer.drawText(position, string, base.foreground, font);
      }

      renderer.popClipRect();
    }
  }

  for (int index = first; index < last; ++index) {
    for (auto side : {Left, Right}) {
      drawActions(renderer, theme, index, side);
    }
  }

  renderer.popClipRect();
  renderer.drawRectFilled({view.x, top, view.width, headerHeight}, header.background);
  renderer.drawRectFilled({view.x, view.y - 1, view.width, 1}, header.border);
  for (int col = 0; col < 3; ++col) {
    const auto title = col == 1 ? tr("Result") : m_headers[col == 2];
    const float indent = !col && view.width >= 132 ? 57.f : 6.f;
    Rect area{start[col] + indent, top, util::max(0.f, width - indent), headerHeight};
    renderer.pushClipRect(area);
    const auto size = renderer.measureText(title);
    renderer.drawText({area.x, util::centerTextInRect(area, size).y}, title, header.foreground);
    renderer.popClipRect();
  }

  if (view.width > 450 && m_current >= 0) {
    const auto label = trFormat("{} of {}", m_current + 1, changeCount());
    Rect counter{left, top, rail, headerHeight};
    renderer.pushClipRect(counter);
    renderer.drawText(util::centerTextInRect(counter, renderer.measureText(label)), label, header.foreground);
    renderer.popClipRect();
  }

  for (bool next : {false, true}) {
    const auto box = navigationButtonRect(next);
    if (box.width <= 0) {
      continue;
    }

    bool hot = changeCount() && box.contains(m_pointer);
    if (hot) {
      renderer.drawRectFilled(box, m_navigationPress ? selection.border : selection.background, 4);
    }

    detail::drawArrow(renderer, box, next ? detail::Arrow::Down : detail::Arrow::Up, changeCount() ? selection.foreground : gutter.foreground);
  }

  m_viewport.render(renderer, theme);
}
} // namespace glacier
