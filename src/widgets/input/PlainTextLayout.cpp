#include "core/TextClustersPriv.hpp"
#include "glacier/core/Font.hpp"
#include "glacier/core/TextShaper.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "widgets/input/PlainTextLayoutPriv.hpp"
#include "widgets/input/TextSelection.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <hb.h>
#include <limits>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

namespace glacier::detail {
namespace {
bool newline(char ch) {
  return ch == '\n' || ch == '\r';
}

bool space(char ch) {
  return ch == ' ' || ch == '\t';
}

bool word(unsigned char ch) {
  return ch >= 0x80 || (std::isalnum(ch) != 0) || ch == '_';
}

} // namespace

void PlainTextLayout::split() {
  m_clusters.clear();
  if (!m_text->empty() && m_text->size() <= static_cast<size_t>(std::numeric_limits<int>::max())) {
    std::unique_ptr<hb_buffer_t, decltype(&hb_buffer_destroy)> const buffer(hb_buffer_create(), hb_buffer_destroy);
    const int length = static_cast<int>(m_text->size());
    hb_buffer_add_utf8(buffer.get(), m_text->data(), length, 0, length);
    unsigned count = 0;
    const auto* chars = hb_buffer_get_glyph_infos(buffer.get(), &count);
    int regionalCount = 0;
    for (unsigned index = 0; index < count; ++index) {
      const auto code = chars[index].codepoint;
      if ((index == 0U) || !joins(chars[index - 1].codepoint, code, regionalCount)) {
        m_clusters.push_back({.offset = chars[index].cluster});
      }

      regionalCount = regional(code) ? regionalCount + 1 : 0;
    }
  }

  if (m_clusters.empty()) {
    for (size_t pos = 0; pos < m_text->size(); pos = advanceText(*m_text, pos, true)) {
      m_clusters.push_back({.offset = pos});
    }
  }

  m_clusters.push_back({.offset = m_text->size()});
}

void PlainTextLayout::invalidate() {
  m_rows.clear();
  m_clusters.clear();
  m_height = 0;
}

void PlainTextLayout::reset() {
  invalidate();
  m_bar = {};
  m_first = 0;
  m_shift = 0;
  m_wheel = 0;
}

float PlainTextLayout::preferredLineHeight() const {
  if (m_height > 0 && m_revision == FontManager::current().metricsRevision()) {
    return m_height;
  }

  // A short label fits in the shaping cache. Large documents get their
  // precise row height during wrapping, without a second document pass.
  const auto sample = m_text->empty() || m_text->size() > 512 ? std::string_view("Mg") : std::string_view(*m_text);
  return util::max(1.F, std::ceil(measureDefaultText(sample).height) + 3);
}

void PlainTextLayout::format(Rect bounds, bool wrap, bool scroll, bool rtl) {
  const auto revision = FontManager::current().metricsRevision();
  const bool reusable = m_revision == revision && !m_rows.empty() && m_wrap == wrap && m_scroll == scroll && m_rtl == rtl;
  if (reusable && bounds.size() == m_bounds.size()) {
    m_bounds = bounds;
    m_clip.x = rtl ? bounds.right() - m_clip.width : bounds.x;
    m_clip.y = bounds.y;
    return;
  }

  m_revision = revision;
  m_rtl = rtl;
  m_wrap = wrap;
  m_scroll = scroll;
  m_bounds = m_clip = bounds;
  if (m_clusters.empty()) {
    split();
  }

  // Unwrapped row boundaries and glyph positions are independent of the viewport.
  if (!reusable || wrap) {
    wrapRows(bounds.width);
  }

  m_page = util::max(1, static_cast<int>(bounds.height / m_height));
  if (scroll && count() > static_cast<size_t>(m_page)) {
    m_clip.width = util::max(0.F, bounds.width - track().bounds.width);
    if (rtl) {
      m_clip.x = bounds.right() - m_clip.width;
    }

    if (wrap) {
      wrapRows(util::max(1.F, m_clip.width));
      m_page = util::max(1, static_cast<int>(bounds.height / m_height));
    }
  }

  if (wrap) {
    m_shift = 0;
  } else {
    m_shift = util::min(m_shift, util::max(0.F, m_width - m_clip.width));
  }

  scrollBy(0);
}

size_t PlainTextLayout::fit(size_t start, size_t end, float width) const {
  if (!m_wrap || start == end || width <= 0) {
    return end;
  }

  // Exponential search bounds each measurement to the local line. Even a
  // long paragraph without spaces makes progress by at least one grapheme.
  const auto fits = [&](size_t stop) {
    const auto from = m_clusters.at(start).offset;
    return measureDefaultText(std::string_view(*m_text).substr(from, m_clusters.at(stop).offset - from)).width <= width;
  };

  size_t low = start + 1;
  size_t high = low;
  while (high < end) {
    high = util::min(end, high + (high - start));
    if (!fits(high)) {
      break;
    }

    low = high;
  }

  while (high - low > 1) {
    const size_t mid = low + ((high - low) / 2);
    if (fits(mid)) {
      low = mid;
    } else {
      high = mid;
    }
  }

  if (low == end) {
    return end;
  }

  if (space(m_text->at(m_clusters.at(low).offset))) {
    return low + 1;
  }

  for (size_t stop = low; stop > start; --stop) {
    const char ch = m_text->at(m_clusters.at(stop - 1).offset);
    if (space(ch) || ch == '-') {
      return stop;
    }
  }

  return low;
}

void PlainTextLayout::wrapRows(float width) {
  m_rows.clear();
  const auto metrics = FontManager::current().shape("Mg");
  m_ascent = metrics.ascent;
  m_height = metrics.height;
  m_width = 0;
  size_t start = 0;
  for (size_t end = 0; end < m_clusters.size(); ++end) {
    const size_t offset = m_clusters.at(end).offset;
    if (offset < m_text->size() && (m_mode == Mode::SingleLine || !newline(m_text->at(offset)))) {
      continue;
    }

    const auto first = m_clusters.at(start).offset;
    const auto paragraph = TextShaper::detectDirection(std::string_view(*m_text).substr(first, offset - first), TextDirection::Auto);
    if (start == end) {
      shape(start, end, paragraph);
    }

    while (start < end) {
      const auto stop = fit(start, end, width);
      shape(start, stop, paragraph);
      start = stop;
    }

    start = end + 1;
  }

  // Rows share a baseline and a constant stride for selection and scrolling.
  m_height = std::ceil(m_height) + 3;
}

void PlainTextLayout::shape(size_t start, size_t end, TextDirection paragraph) {
  const auto from = m_clusters.at(start).offset;
  const auto to = m_clusters.at(end).offset;
  const auto content = std::string_view(*m_text).substr(from, to - from);
  auto const& fonts = FontManager::current();
  ShapingOptions options;
  // Keep the paragraph base direction across wraps. Numeric-only fields
  // align with the widget but the digits themselves still advance LTR.
  if (m_wrap && paragraph != TextDirection::Auto && paragraph != TextShaper::detectDirection(content)) {
    options.direction = paragraph;
  }

  const auto run = options.direction == TextDirection::Auto ? fonts.shape(content) : fonts.shape(content, fonts.defaultFont(), options);
  const bool rtl = run.direction == TextDirection::RightToLeft;
  const bool alignRight = paragraph == TextDirection::Auto ? m_rtl : paragraph == TextDirection::RightToLeft;
  m_rows.push_back({.start = from, .end = to, .width = run.totalAdvance, .ascent = run.ascent, .rtl = rtl, .alignRight = alignRight, .mixed = !run.embeddings.empty(), .direction = options.direction});
  const auto below = util::max(m_height - m_ascent, run.height - run.ascent);
  m_ascent = util::max(m_ascent, run.ascent);
  m_height = m_ascent + below;
  m_width = util::max(m_width, run.totalAdvance);
  auto level = static_cast<std::uint8_t>(rtl);
  auto change = run.embeddings.begin();
  for (size_t pos = start; pos < end; ++pos) {
    auto& cluster = m_clusters.at(pos);
    while (change != run.embeddings.end() && from + change->cluster <= cluster.offset) {
      level = change->level;
      ++change;
    }

    cluster.level = level;
    cluster.start = -1;
  }

  float pen = 0;
  for (const auto& glyph : run.glyphs) {
    auto& cluster = m_clusters.at(index(from + glyph.cluster));
    if (cluster.start < 0) {
      cluster.start = pen;
    }

    pen += glyph.xAdvance;
    cluster.end = pen;
  }

  // Split a ligature's advance among its selectable graphemes. The shaped
  // run is in visual order, while offsets remain in storage order.
  for (size_t pos = start; pos < end;) {
    size_t next = pos + 1;
    while (next < end && m_clusters.at(next).start < 0) {
      ++next;
    }

    const auto& first = m_clusters.at(pos);
    const float left = util::max(0.F, first.start);
    const float right = first.start < 0 ? left : first.end;
    const bool reversed = (first.level & 1U) != 0;
    const float advance = (reversed ? left - right : right - left) / static_cast<float>(next - pos);
    float penX = reversed ? right : left;
    while (pos < next) {
      auto& cluster = m_clusters.at(pos++);
      cluster.start = penX;
      penX += advance;
      cluster.end = penX;
    }
  }
}

size_t PlainTextLayout::index(size_t offset) const {
  const auto iter = std::ranges::upper_bound(m_clusters, offset, {}, &Cluster::offset);
  return static_cast<size_t>(iter - m_clusters.begin() - 1);
}

size_t PlainTextLayout::snap(size_t offset) const {
  return m_clusters.at(index(offset)).offset;
}

size_t PlainTextLayout::step(size_t offset, bool right) const {
  auto pos = index(offset);
  if (right && pos + 1 < m_clusters.size()) {
    ++pos;
  } else if (!right && (pos != 0U)) {
    --pos;
  }

  return m_clusters.at(pos).offset;
}

size_t PlainTextLayout::lineAt(Caret caret) const {
  const auto iter = std::ranges::upper_bound(m_rows, caret.offset, {}, &Row::start);
  const size_t line = static_cast<size_t>(iter - m_rows.begin() - 1);
  return caret.previousRow && (line != 0U) && m_rows.at(line - 1).end == caret.offset ? line - 1 : line;
}

float PlainTextLayout::origin(const Row& row) const {
  const float shift = util::min(m_shift, util::max(0.F, row.width - m_clip.width));
  return row.alignRight ? m_clip.right() - row.width + shift : m_clip.x - shift;
}

float PlainTextLayout::position(const Row& row, size_t pos, Caret::Edge edge) const {
  const auto& next = m_clusters.at(pos);
  if (edge == Caret::Edge::Leading && next.offset < row.end) {
    return next.start;
  }

  if (edge == Caret::Edge::Trailing && next.offset > row.start) {
    return m_clusters.at(pos - 1).end;
  }

  if (next.offset == row.start) {
    return row.rtl ? row.width : 0.F;
  }

  if (next.offset == row.end) {
    return row.rtl ? 0.F : row.width;
  }

  // At a split caret, arrow keys follow the edge in the outer run.
  // A pointer can explicitly choose the adjacent run's opposite edge.
  const auto& previous = m_clusters.at(pos - 1);
  return previous.level < next.level ? previous.end : next.start;
}

float PlainTextLayout::column(Caret caret) const {
  const auto& current = row(lineAt(caret));
  return origin(current) + position(current, index(caret.offset), caret.edge);
}

PlainTextLayout::Caret PlainTextLayout::at(size_t line, float column) const {
  const auto& current = row(line);
  const float target = column - origin(current);
  Caret nearest{.offset = current.start};
  float distance = std::numeric_limits<float>::max();
  const auto end = index(current.end);
  for (size_t pos = index(current.start); pos <= end; ++pos) {
    const float gap = std::abs(target - position(current, pos));
    if (gap < distance) {
      distance = gap;
      nearest = {.offset = m_clusters.at(pos).offset, .previousRow = pos == end};
    }
  }

  return nearest;
}

PlainTextLayout::Caret PlainTextLayout::hit(Vec2 point) const {
  const int target = m_first + static_cast<int>(std::floor((point.y - m_clip.y) / m_height));
  const auto line = static_cast<size_t>(util::clamp(target, 0, static_cast<int>(count()) - 1));
  const auto& current = row(line);
  const float localX = point.x - origin(current);
  const auto end = index(current.end);
  for (size_t pos = index(current.start); pos < end; ++pos) {
    const auto& cluster = m_clusters.at(pos);
    const auto [left, right] = std::minmax(cluster.start, cluster.end);
    if (localX > left && localX < right) {
      if (std::abs(localX - cluster.start) < std::abs(localX - cluster.end)) {
        return {.offset = cluster.offset, .previousRow = false, .edge = Caret::Edge::Leading};
      }

      return {.offset = m_clusters.at(pos + 1).offset, .previousRow = pos + 1 == end, .edge = Caret::Edge::Trailing};
    }
  }

  return at(line, point.x);
}

PlainTextLayout::Caret PlainTextLayout::adjacent(size_t line, Caret caret, bool right, bool byWord) const {
  const auto& current = row(line);
  const bool forward = right != current.rtl;
  if (current.mixed && current.width > 0) {
    // A logical offset can have two x coordinates at a direction change.
    // Pick the next distinct primary position in the requested direction.
    const float localX = position(current, index(caret.offset), caret.edge);
    const auto start = index(current.start);
    const auto end = index(current.end);
    float distance = std::numeric_limits<float>::max();
    std::optional<Caret> nearest;
    for (size_t pos = start; pos <= end; ++pos) {
      if (byWord && pos > start && pos < end && word(m_text->at(m_clusters.at(pos - 1).offset)) && word(m_text->at(m_clusters.at(pos).offset))) {
        continue;
      }

      const float delta = position(current, pos) - localX;
      const float gap = right ? delta : -delta;
      if (gap > .01f && gap < distance) {
        distance = gap;
        nearest = Caret{.offset = m_clusters.at(pos).offset, .previousRow = pos == end};
      }
    }

    if (nearest) {
      return *nearest;
    }
  } else if (forward ? caret.offset < current.end : caret.offset > current.start) {
    auto offset = step(caret.offset, forward);
    if (byWord) {
      const auto range = wordAt({.offset = forward ? caret.offset : offset});
      offset = util::clamp(forward ? range.second : range.first, current.start, current.end);
    }

    return {.offset = offset, .previousRow = offset == current.end};
  }

  if (forward && line + 1 < count()) {
    return {.offset = row(line + 1).start};
  }

  if (!forward && (line != 0U)) {
    return {.offset = row(line - 1).end, .previousRow = true};
  }

  return caret;
}

PlainTextLayout::Caret PlainTextLayout::horizontal(Caret caret, Caret& anchor, const render::InputEvent& event) const {
  using enum render::InputEventType;
  const bool right = event.type == KeyRight;
  const auto line = lineAt(caret);
  if (!event.shift && caret.offset != anchor.offset) {
    const auto other = lineAt(anchor);
    const bool later = line == other ? column(caret) > column(anchor) : (line > other) != row(util::min(line, other)).rtl;
    return right == later ? caret : anchor;
  }

  const auto& current = row(line);
  const bool extending = event.shift && caret.offset == anchor.offset;
  if (current.mixed && !event.control && (extending || caret.edge != Caret::Edge::Primary)) {
    // When selecting from a split boundary, start on the side of the
    // grapheme being selected. That keeps a digit selectable by itself.
    const float localX = position(current, index(caret.offset), caret.edge);
    const auto end = index(current.end);
    for (size_t pos = index(current.start); pos < end; ++pos) {
      const auto& cluster = m_clusters.at(pos);
      const bool forward = (cluster.start < cluster.end) == right;
      const float nearEdge = forward ? cluster.start : cluster.end;
      if (std::abs(nearEdge - localX) > .01f || cluster.start == cluster.end) {
        continue;
      }

      const Caret leading{.offset = cluster.offset, .previousRow = false, .edge = Caret::Edge::Leading};
      const Caret trailing{.offset = m_clusters.at(pos + 1).offset, .previousRow = pos + 1 == end, .edge = Caret::Edge::Trailing};
      if (extending) {
        anchor = forward ? leading : trailing;
      }

      return forward ? trailing : leading;
    }
  }

  return adjacent(line, caret, right, event.control);
}

std::pair<size_t, size_t> PlainTextLayout::wordAt(Caret caret) const {
  size_t start = snap(caret.offset);
  if (start == m_text->size() || caret.edge == Caret::Edge::Trailing) {
    start = step(start, false);
  }

  size_t end = step(start, true);
  if (start < end && word(m_text->at(start))) {
    while ((start != 0U) && word(m_text->at(step(start, false)))) {
      start = step(start, false);
    }

    while (end < m_text->size() && word(m_text->at(end))) {
      end = step(end, true);
    }
  }

  return {start, end};
}

ViewScrollBar::Track PlainTextLayout::track() const {
  return m_scroll ? ViewScrollBar::track(m_bounds, 0, static_cast<int>(count()), m_page, m_rtl) : ViewScrollBar::Track{};
}

void PlainTextLayout::scrollBy(int rows) {
  m_first = util::clamp(m_first + rows, 0, track().maximum);
}

bool PlainTextLayout::scroll(const render::InputEvent& event, bool hovered) {
  using enum render::InputEventType;

  if (event.type == MouseWheel) {
    if (!hovered || (track().maximum == 0) || !std::isfinite(event.y)) {
      return false;
    }

    m_wheel -= util::clamp(event.y, -1000.F, 1000.F) * 3;
    const int rows = static_cast<int>(m_wheel);
    m_wheel -= static_cast<float>(rows);
    const int previous = m_first;
    scrollBy(rows);
    return rows == 0 || previous != m_first;
  }

  return m_bar.handle(track(), event, m_first);
}

void PlainTextLayout::reveal(Caret caret) {
  const int line = static_cast<int>(lineAt(caret));
  m_first = util::clamp(m_first, line - m_page + 1, line);
  scrollBy(0);
  if (!m_wrap) {
    const auto& current = row(static_cast<size_t>(line));
    const float localX = position(current, index(caret.offset), caret.edge);
    const float distance = util::max(0.F, current.alignRight ? current.width - localX : localX);
    m_shift = util::clamp(m_shift, util::max(0.F, distance - util::max(0.F, m_clip.width)), distance);
  }
}

void PlainTextLayout::paint(render::Renderer& renderer, const Theme& theme, Color ink, Caret caret, size_t anchor, bool showCaret) const {
  if (m_clip.width <= 0 || m_clip.height <= 0) {
    return;
  }

  const auto [first, last] = std::minmax(caret.offset, anchor);
  const auto current = lineAt(caret);
  const float originY = m_mode == Mode::SingleLine ? m_clip.y + ((m_clip.height - m_height) * .5f) : m_clip.y;
  renderer.pushClipRect(m_clip);
  const auto firstLine = static_cast<size_t>(m_first);
  for (auto line = firstLine; line < count(); ++line) {
    const float top = originY + (static_cast<float>(line - firstLine) * m_height);
    if (top >= m_clip.bottom()) {
      break;
    }

    const auto& row = m_rows.at(line);
    const auto content = std::string_view(*m_text).substr(row.start, row.end - row.start);
    const Vec2 pen{.x = origin(row), .y = top + 1 + m_ascent - row.ascent};
    const auto draw = [&](Color color) {
      if (row.direction == TextDirection::Auto) {
        renderer.drawText(pen, content, color);
      } else {
        ShapingOptions options;
        options.direction = row.direction;
        renderer.drawText(pen, content, color, FontManager::current().defaultFont(), options);
      }
    };

    draw(ink);

    const auto highlight = [&](float left, float right) {
      const Rect selection{.x = pen.x + left, .y = top, .width = right - left, .height = m_height};
      renderer.drawRectFilled(selection, theme.palette.accent);
      renderer.pushClipRect(selection);
      draw(theme.palette.accentText);
      renderer.popClipRect();
    };

    if (first < last && first <= row.end && last > row.start) {
      const auto stop = index(util::min(last, row.end));
      float left = 0;
      float right = 0;
      for (size_t pos = index(util::max(first, row.start)); pos < stop; ++pos) {
        const auto& cluster = m_clusters.at(pos);
        const auto [begin, end] = std::minmax(cluster.start, cluster.end);
        if (left == right || begin > right + .01f || end < left - .01f) {
          if (left < right) {
            highlight(left, right);
          }

          left = begin;
          right = end;
        } else {
          left = util::min(left, begin);
          right = util::max(right, end);
        }
      }

      if (left < right) {
        highlight(left, right);
      }

      if (last > row.end && row.end < m_text->size() && newline(m_text->at(row.end))) {
        const auto width = measureDefaultText(" ").width;
        highlight(row.rtl ? -width : row.width, row.rtl ? 0.F : row.width + width);
      }
    } else if (showCaret && current == line) {
      const float caretX = util::clamp(column(caret), m_clip.x, util::max(m_clip.x, m_clip.right() - 2));
      renderer.drawRectFilled({.x = caretX, .y = top + 1, .width = 1.5F, .height = m_height - 2}, theme.palette.accent);
    }
  }

  renderer.popClipRect();
  m_bar.paint(renderer, theme, track(), m_first);
}
} // namespace glacier::detail
