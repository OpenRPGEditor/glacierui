#include "glacier/widgets/views/DiffView.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/util/Utilities.hpp"

#include "../core/ControlArrows.hpp"
#include <array>
#include <cmath>
#include <cstddef>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace glacier {
namespace {
constexpr float gkButtonSize = 20;
constexpr float gkHeaderHeight = 28;
constexpr float gkPadding = 8;
constexpr float gkGapButton = 26;

// Font Awesome Free 6.7.2 arrows-up-down, Fonticons, Inc. (CC BY 4.0).
// Draw the SVG centerlines in theme ink, omitting the unavailable end.
void drawExpand(render::Renderer& renderer, const Rect& button, Color ink, bool up, bool down) {
  const auto center = util::rectCenter(button);
  const float unit = util::min(16.F, button.height - 4.F) / 512.F;
  const auto point = [&](float horizontal, float vertical) {
    return Vec2{.x = center.x + ((horizontal - 160.F) * unit), .y = center.y + ((vertical - 256.F) * unit)};
  };

  const auto stroke = 64.F * unit;
  const std::array stem{point(160, 32), point(160, 480)};
  renderer.drawStroke(stem, ink, stroke);
  if (up) {
    const std::array head{point(64, 128), stem.front(), point(256, 128)};
    renderer.drawStroke(head, ink, stroke);
  }

  if (down) {
    const std::array head{point(64, 384), stem.back(), point(256, 384)};
    renderer.drawStroke(head, ink, stroke);
  }
}

} // namespace

std::string DiffView::displayLine(std::string_view line) {
  std::string out;
  out.reserve(line.size());
  for (char c : line) {
    if (c == '\t') {
      out.append("    ");
    } else if (c != '\r' && c != '\n') {
      out.push_back(c);
    }
  }

  return out;
}

DiffView::DiffView(Widget* parent)
: Widget(parent, "DiffView")
, m_headers{tr("Original"), tr("Modified")} {}

bool DiffView::setFont(FontDescriptor font) {
  if (!(font.pointSize >= 1 && font.pointSize <= 256) || !FontManager::current().findFont(font.family, font.weight, font.italic)) {
    return false;
  }

  m_font = std::move(font);
  m_measure = true;
  m_reveal = true;
  return true;
}

void DiffView::setTexts(std::string_view left, std::string_view right) {
  m_diff.compare(left, right);
  resetComparison();
}

void DiffView::setSections(std::span<const LineDiff::Section> sections, int anchorGap, bool fromTop) {
  const auto offset = m_viewport.offset();
  const int oldGap = m_diff.gapRow(anchorGap);
  const bool anchored = oldGap >= 0;
  const auto oldRows = static_cast<float>(m_diff.rows().size());
  setChangeActionsVisible(false);
  m_diff.compareSections(sections);
  resetComparison(anchored ? m_current : 0);
  m_reveal = false;
  if (anchored) {
    // Keep the button under the pointer while more context remains.
    // On the last click hold the adjacent block in place.
    const int newGap = m_diff.gapRow(anchorGap);
    const float added = static_cast<float>(m_diff.rows().size()) - oldRows;
    float shift = fromTop ? 0.F : added;
    if (oldGap > 0 && newGap >= 0) {
      shift = static_cast<float>(newGap - oldGap);
    }

    m_viewport.scrollTo(offset.x, offset.y + (shift * m_lineHeight));
  }
}

void DiffView::resetComparison(int current) {
  m_numbers = {};
  m_largestNumber = m_diff.rows().size();
  m_choices.assign(changeCount(), std::nullopt);
  m_gapPress.reset();
  m_press.reset();
  m_navigationPress = 0;
  m_renumber = true;
  m_viewport.scrollTo(0, 0);
  m_measure = true;
  arrange();
  setCurrentChange(util::min(current, changeCount() - 1));
}

void DiffView::setLineNumbers(std::vector<std::size_t> left, std::vector<std::size_t> right) {
  m_numbers = {std::move(left), std::move(right)};
  m_largestNumber = m_diff.rows().size();
  for (const auto& side : m_numbers) {
    for (const auto number : side) {
      m_largestNumber = util::max(m_largestNumber, number);
    }
  }

  m_measure = true;
}

std::size_t DiffView::lineNumber(LineDiff::Side side, std::size_t index) const {
  const auto& numbers = side == LineDiff::Side::Left ? m_numbers.front() : m_numbers.back();
  return index < numbers.size() ? numbers.at(index) : index + 1;
}

void DiffView::setHeaders(std::string left, std::string right) {
  m_headers = {std::move(left), std::move(right)};
}

void DiffView::setGeometry(const Rect& bounds) {
  Widget::setGeometry(bounds);
  arrange();
}

void DiffView::arrange() {
  auto area = geometry().inset(Margins::uniform(1));
  area.y += gkHeaderHeight;
  area.height = util::max(0.F, area.height - gkHeaderHeight);
  const float reserved = m_actions ? (2.F * (area.width + util::min((2 * m_gutter) + (2 * gkButtonSize) + 24, area.width * .2F)) / 3) - m_gutter : area.width * .5F;
  m_viewport.layout(area, reserved + m_gutter + m_contentWidth + (gkPadding * 2), m_lineHeight * static_cast<float>(m_diff.rows().size()));
}

void DiffView::setCurrentChange(int index) {
  if (index < -1 || index >= changeCount()) {
    return;
  }

  const bool changed = m_current != index;
  m_current = index;
  m_reveal = index >= 0;
  reveal();
  if (changed) {
    currentChanged.emit(index);
  }
}

void DiffView::reveal() {
  if (!m_reveal || m_measure || m_viewport.view().height <= 0 || m_current < 0) {
    return;
  }

  const auto& change = m_diff.changes()[m_current];
  const float padding = util::max(0.f, (m_viewport.view().height - m_lineHeight * change.count) / 2);
  m_viewport.scrollTo(m_viewport.offset().x, change.first * m_lineHeight - padding);
  m_reveal = false;
}

void DiffView::move(int offset) {
  if (const int count = changeCount()) {
    setCurrentChange(m_current < 0 ? (offset > 0 ? 0 : count - 1) : (m_current + count + offset) % count);
  }
}

void DiffView::setChangeActionsVisible(bool visible) {
  if (m_actions == visible) {
    return;
  }

  m_actions = visible;
  m_measure = true;
  m_gapPress.reset();
  m_press.reset();
  m_navigationPress = 0;
  arrange();
}

void DiffView::setResolution(int change, std::optional<LineDiff::Side> side) {
  if (change < 0 || change >= changeCount() || m_choices[change] == side) {
    return;
  }

  m_choices[change] = side;
  m_renumber = true;
}

std::optional<LineDiff::Side> DiffView::resolution(int change) const {
  return change >= 0 && change < changeCount() ? m_choices[change] : std::nullopt;
}

void DiffView::numberResult() const {
  if (!m_renumber) {
    return;
  }

  m_offsets.resize(m_diff.rows().size() + 1);
  m_offsets.front() = {};
  for (size_t i = 0; i < m_diff.rows().size(); ++i) {
    const auto& row = m_diff.rows()[i];
    const auto& count = m_offsets[i];
    const bool fromRight = resolution(row.change) == LineDiff::Side::Right;
    m_offsets[i + 1] = {count[0] + (row.left >= 0), count[1] + ((fromRight ? row.right : row.left) >= 0), count[2] + (row.right >= 0)};
  }

  m_renumber = false;
}

float DiffView::bridgeWidth() const {
  return util::min(m_viewport.view().width * .2F, (2 * m_gutter) + (2 * gkButtonSize) + 24);
}

float DiffView::laneOffset(int column) const {
  numberResult();
  if (m_offsets.size() < 2) {
    return 0;
  }

  const float height = m_viewport.view().height;
  const float center = (m_viewport.offset().y + height * .5f) / m_lineHeight;
  const size_t row = util::min(size_t(center), m_offsets.size() - 2);
  const float position = util::lerp(float(m_offsets[row][column]), float(m_offsets[row + 1][column]), center - float(row));
  float maximum = util::max(0.f, m_offsets.back()[column] * m_lineHeight - height);
  return util::clamp(position * m_lineHeight - height * .5f, 0.f, maximum);
}

int DiffView::firstChangeAt(float y, int column) const {
  const float line = (y - m_viewport.view().y + laneOffset(column)) / m_lineHeight;
  const auto& changes = m_diff.changes();
  auto found = std::lower_bound(changes.begin(), changes.end(), line, [&](const auto& c, float target) {
    auto last = util::max(m_offsets[c.first + c.count][column], m_offsets[c.first][column] + 1);
    return last <= target;
  });

  return int(found - changes.begin());
}

int DiffView::changeAt(Vec2 pos) const {
  const auto view = m_viewport.view();
  const float third = (view.width - 2 * bridgeWidth()) / 3;
  const int col = pos.x < view.x + third + bridgeWidth() * .5f ? 0 : pos.x > view.right() - third - bridgeWidth() * .5f ? 2 : 1;
  const int change = firstChangeAt(pos.y, col);
  if (change >= changeCount()) {
    return -1;
  }

  const auto& group = m_diff.changes()[change];
  return view.y + m_lineHeight * m_offsets[group.first][col] - laneOffset(col) <= pos.y ? change : -1;
}

Rect DiffView::navigationButtonRect(bool next) const {
  const auto view = m_viewport.view();
  if (!m_actions || view.width < 132) {
    return {};
  }

  return {.x = view.x + 3 + (next ? 25.F : 0.F), .y = view.y - gkHeaderHeight + 2, .width = 24, .height = gkHeaderHeight - 4};
}

Rect DiffView::changeActionRect(int change, LineDiff::Side side, bool accept) const {
  if (!m_actions || change < 0 || change >= changeCount()) {
    return {};
  }

  const auto view = m_viewport.view();
  const auto bridge = bridgeWidth();
  const auto width = (view.width - 2 * bridge) / 3;
  if (bridge < 2 * gkButtonSize) {
    return {};
  }

  const bool left = side == LineDiff::Side::Left;
  const int column = left ? 0 : 2;
  const auto& block = m_diff.changes()[change];
  const float origin = view.y - laneOffset(column);
  const float top = origin + m_offsets[block.first][column] * m_lineHeight;
  const float end = util::max(top + m_lineHeight, origin + m_offsets[block.first + block.count][column] * m_lineHeight);
  if (end <= view.y || top >= view.bottom()) {
    return {};
  }

  const float y = util::min(util::max(view.y, top), end - m_lineHeight);
  const float buttonX = left ? view.x + width + (accept ? gkButtonSize : 0) : view.right() - width - (accept ? 2 * gkButtonSize : gkButtonSize);
  return {.x = buttonX, .y = y, .width = gkButtonSize, .height = m_lineHeight};
}

std::optional<DiffView::ActionHit> DiffView::actionAt(Vec2 point) const {
  if (!m_actions || !m_viewport.view().contains(point)) {
    return {};
  }

  bool left = point.x < m_viewport.view().x + m_viewport.view().width / 2;
  int change = firstChangeAt(point.y, left ? 0 : 2);
  auto side = left ? LineDiff::Side::Left : LineDiff::Side::Right;
  for (bool accept : {true, false}) {
    auto area = changeActionRect(change, side, accept);
    if (area.width > 0 && area.contains(point)) {
      return ActionHit{change, side, accept};
    }
  }

  return {};
}

void DiffView::drawActions(render::Renderer& renderer, const Theme& theme, int change, LineDiff::Side side) {
  const auto& palette = theme.palette;
  const auto idle = styled(theme, "DiffAction", {.foreground = palette.textPrimary, .background = palette.surfaceHover, .border = palette.surfaceActive});
  for (bool accept : {true, false}) {
    auto button = changeActionRect(change, side, accept);
    if (button.width <= 0) {
      continue;
    }

    const bool hot = button.contains(m_pointer) && m_viewport.view().contains(m_pointer);
    const bool pressed = hot && m_press == ActionHit{change, side, accept};
    const bool chosen = resolution(change) == side;
    if (hot || pressed) {
      renderer.drawRectFilled(button.inset(Margins::uniform(1)), pressed ? idle.border : idle.background, 3);
    }

    const Color ink = hot ? (accept ? palette.accent : palette.danger) : chosen && accept ? palette.success : idle.foreground;
    const auto center = util::rectCenter(button);
    if (accept) {
      const auto dir = side == LineDiff::Side::Left ? detail::Arrow::Right : detail::Arrow::Left;
      for (float x : {-2.5f, 2.5f}) {
        detail::drawArrow(renderer, {center.x + x - 6, center.y - 7, 12, 14}, dir, ink);
      }
    } else {
      renderer.drawLine({center.x - 4, center.y - 4}, {center.x + 4, center.y + 4}, ink, 1.5f);
      renderer.drawLine({center.x + 4, center.y - 4}, {center.x - 4, center.y + 4}, ink, 1.5f);
    }
  }
}

Rect DiffView::gapButtonRect(int gap) const {
  return gapControl(m_diff.gapRow(gap));
}

Rect DiffView::gapControl(int row) const {
  if (m_actions || m_diff.gap(row) < 0) {
    return {};
  }

  const auto view = m_viewport.view();
  const float width = util::min(gkGapButton, util::max(0.F, view.width - gkPadding));
  const float buttonX = view.x + gkPadding;
  const float y = m_viewport.origin().y + static_cast<float>(row) * m_lineHeight;
  const Rect button{.x = buttonX, .y = y, .width = width, .height = m_lineHeight};
  return button;
}

std::optional<DiffView::GapHit> DiffView::gapAt(Vec2 point) const {
  if (!m_viewport.view().contains(point) || m_actions) {
    return {};
  }

  const auto row = static_cast<int>((point.y - m_viewport.origin().y) / m_lineHeight);
  const int index = m_diff.gap(row);
  if (index >= 0 && gapControl(row).contains(point)) {
    return GapHit{.index = index, .fromTop = row != 0};
  }

  return {};
}

bool DiffView::handleEvent(const render::InputEvent& event) {
  using enum render::InputEventType;
  if (!isVisible() || !isEnabled()) {
    m_gapPress.reset();
    return false;
  }

  if (event.type == MouseMove || event.type == MouseDown || event.type == MouseUp) {
    m_pointer = {event.x, event.y};
  }

  if (event.type == MouseDown) {
    setFocused(geometry().contains(m_pointer));
  }

  if (event.type == FocusLost) {
    setFocused(false);
  }

  if (event.type == MouseLeave || event.type == FocusLost) {
    m_pointer = {-1, -1};
  }

  if (event.type == FocusLost || event.type == MouseDown || event.type == MouseWheel || event.type == KeyEscape || (event.type == MouseMove && event.leftButtonHeld == false)) {
    m_gapPress.reset();
    m_press.reset();
    m_navigationPress = 0;
  }

  if (m_actions && changeCount() && event.type == MouseDown && event.button == 1) {
    for (bool next : {false, true}) {
      auto box = navigationButtonRect(next);
      if (box.width > 0 && box.contains(m_pointer)) {
        m_navigationPress = next ? 1 : -1;
        return true;
      }
    }
  }

  if (m_gapPress && event.type == MouseUp && event.button == 1) {
    const auto hit = *m_gapPress;
    m_gapPress.reset();
    if (gapAt(m_pointer) == hit) {
      gapRequested.emit(hit.index, hit.fromTop);
    }

    return true;
  }

  if (m_navigationPress && event.type == MouseUp && event.button == 1) {
    int direction = std::exchange(m_navigationPress, 0);
    if (navigationButtonRect(direction > 0).contains(m_pointer)) {
      move(direction);
    }

    return true;
  }

  if (m_press && event.type == MouseUp && event.button == 1) {
    const auto hit = *m_press;
    m_gapPress.reset();
    m_press.reset();
    if (actionAt(m_pointer) == hit) {
      auto choice = hit.accept ? hit.side : hit.side == LineDiff::Side::Left ? LineDiff::Side::Right : LineDiff::Side::Left;
      setCurrentChange(hit.change);
      changeRequested.emit(hit.change, choice);
    }

    return true;
  }

  if (m_viewport.handle(event, m_pointer)) {
    return true;
  }

  if (event.type == MouseDown && event.button == 1 && m_viewport.view().contains(m_pointer)) {
    m_gapPress = gapAt(m_pointer);
    if (m_gapPress) {
      return true;
    }

    if ((m_press = actionAt(m_pointer))) {
      return true;
    }

    if (m_actions) {
      const auto change = changeAt(m_pointer);
      if (change >= 0) {
        setCurrentChange(change);
      }

      return true;
    }

    const int row = int((m_pointer.y - m_viewport.origin().y) / m_lineHeight);
    if (row >= 0 && row < int(m_diff.rows().size()) && m_diff.rows()[row].change >= 0) {
      setCurrentChange(m_diff.rows()[row].change);
    }

    return true;
  }

  if (!isFocused() || !changeCount()) {
    return false;
  }

  switch (event.type) {
  case KeyUp:
    move(-1);
    break;
  case KeyDown:
    move(1);
    break;
  case KeyFindNext:
    move(event.shift ? -1 : 1);
    break;
  case KeyHome:
    setCurrentChange(0);
    break;
  case KeyEnd:
    setCurrentChange(changeCount() - 1);
    break;
  case KeyLeft:
  case KeyRight: {
    if (event.control && m_actions && m_current >= 0) {
      changeRequested.emit(m_current, event.type == KeyLeft ? LineDiff::Side::Left : LineDiff::Side::Right);
      return true;
    }

    const auto offset = m_viewport.offset();
    m_viewport.scrollTo(offset.x + (event.type == KeyLeft ? -48.f : 48.f), offset.y);
    break;
  }
  default:
    return false;
  }

  return true;
}

void DiffView::paint(render::Renderer& renderer, const Theme& theme) {
  using enum LineDiff::Side;
  auto& fonts = FontManager::current();
  if (m_font && !fonts.findFont(m_font->family, m_font->weight, m_font->italic)) {
    m_font.reset();
    m_measure = true;
  }

  const auto& font = m_font ? *m_font : fonts.defaultFont();
  if (m_measure || (!m_font && m_previousFont != font)) {
    m_previousFont = font;
    const auto digits = renderer.measureText(std::to_string(m_largestNumber), font);
    m_lineHeight = util::max(18.f, digits.height + 5);
    m_gutter = util::max(36.f, digits.width + 15);
    m_contentWidth = 0;
    const auto measure = [&](std::string_view line) {
      if (line.empty() || line.size() * (4 * font.pointSize) < m_contentWidth) {
        return;
      }

      m_contentWidth = util::max(m_contentWidth, renderer.measureText(displayLine(line), font).width);
    };

    for (const auto& row : m_diff.rows()) {
      measure(m_diff.line(Left, row.left));
      if (row.change >= 0) {
        measure(m_diff.line(Right, row.right));
      }
    }

    m_measure = false;
    arrange();
    reveal();
  }

  if (m_actions) {
    paintMerge(renderer, theme, font);
    return;
  }

  const auto& palette = theme.palette;
  const Rect bounds = geometry();
  renderer.drawRect(bounds, palette.base, palette.border, 4, 1);
  const auto view = m_viewport.view();
  if (view.width <= 0 || view.height <= 0) {
    return;
  }

  const float half = view.width / 2;
  const auto offset = m_viewport.offset();
  const int first = int(offset.y / m_lineHeight);
  const int last = util::min(int(m_diff.rows().size()), first + int(std::ceil(view.height / m_lineHeight)) + 1);
  for (int side = 0; side < 2; ++side) {
    const float x = view.x + side * half;
    const Rect header{.x = x, .y = view.y - gkHeaderHeight, .width = half, .height = gkHeaderHeight};
    renderer.pushClipRect(header);
    renderer.drawRectFilled(header, palette.surface);
    const auto title = renderer.measureText(m_headers.at(static_cast<std::size_t>(side)));
    renderer.drawText({.x = x + gkPadding, .y = util::centerTextInRect(header, title).y}, m_headers.at(static_cast<std::size_t>(side)), palette.textPrimary);
    renderer.popClipRect();

    renderer.pushClipRect({x, view.y, half, view.height});
    renderer.drawRectFilled({x, view.y, m_gutter, view.height}, palette.surface);
    for (int i = first; i < last; ++i) {
      const auto& row = m_diff.rows()[i];
      const float y = view.y + m_lineHeight * i - offset.y;
      const Rect cell{x, y, half, m_lineHeight};
      const int index = side ? row.right : row.left;
      if (row.change >= 0) {
        const auto color = side ? palette.success : palette.danger;
        auto fill = index < 0 ? palette.border : color;
        const bool active = row.change == m_current;
        fill.a *= active ? .3f : .15f;
        renderer.drawRectFilled(cell, fill);
        if (index >= 0) {
          renderer.drawRectFilled({x, y, 3, m_lineHeight}, color);
        }

        if (active) {
          const auto& change = m_diff.changes()[row.change];
          if (i == change.first) {
            renderer.drawRectFilled({x, y, half, 1}, palette.accent);
          }

          if (i == change.first + change.count - 1) {
            renderer.drawRectFilled({x, y + m_lineHeight - 1, half, 1}, palette.accent);
          }
        }
      }

      if (index < 0) {
        continue;
      }

      const auto source = lineNumber(side == 0 ? LineDiff::Side::Left : LineDiff::Side::Right, static_cast<std::size_t>(index));
      const auto number = source == 0 ? std::string{} : std::to_string(source);
      const auto size = renderer.measureText(number.empty() ? "0" : number, font);
      const float baseline = util::centerTextInRect(cell, size).y;
      renderer.drawText({x + m_gutter - size.width - 6, baseline}, number, palette.textSecondary, font);
      if (half > m_gutter) {
        const auto text = displayLine(m_diff.line(side ? Right : Left, index));
        renderer.pushClipRect({x + m_gutter, y, half - m_gutter, m_lineHeight});
        renderer.drawText({.x = x + m_gutter + gkPadding - offset.x, .y = baseline}, text, palette.viewText.value_or(palette.textPrimary), font);
        renderer.popClipRect();
      }
    }

    renderer.popClipRect();
  }

  renderer.drawRectFilled({.x = view.x + half, .y = view.y - gkHeaderHeight, .width = 1, .height = view.height + gkHeaderHeight}, palette.border);
  // Headings are rows in the same viewport, independent of horizontal
  // scrolling. Paint across the center rule and both number gutters.
  renderer.pushClipRect(view);
  for (int row = first; row < last; ++row) {
    const auto title = m_diff.heading(row);
    const int gap = m_diff.gap(row);
    if (title.empty() && gap < 0) {
      continue;
    }

    const float top = view.y + (m_lineHeight * static_cast<float>(row)) - offset.y;
    const Rect ribbon{.x = view.x, .y = top, .width = view.width, .height = m_lineHeight};
    renderer.drawRectFilled(ribbon, palette.surfaceHover);
    auto tint = palette.accent;
    tint.a *= .12F;
    renderer.drawRectFilled(ribbon, tint);
    renderer.drawRectFilled(Rect{.x = view.x, .y = top, .width = 3.F, .height = m_lineHeight}, palette.accent);
    float labelX = view.x + gkPadding;
    if (gap >= 0) {
      const auto button = gapControl(row);
      const GapHit hit{.index = gap, .fromTop = row != 0};
      const bool hot = gapAt(m_pointer) == hit && isEnabled();
      const bool pressed = hot && m_gapPress == hit;
      auto fill = palette.base;
      if (hot) {
        fill = pressed ? palette.accent : palette.accentHover;
      }

      renderer.drawRect(button.inset(Margins::uniform(1)), fill, palette.border, 3, 1);
      drawExpand(renderer, button, hot ? palette.accentText : palette.textPrimary, std::cmp_less(row + 1, m_diff.rows().size()), row > 0);
      labelX += button.width;
      labelX += gkPadding;
    }

    const auto size = renderer.measureText(title, font);
    const float baseline = util::centerTextInRect(ribbon, size).y;
    renderer.pushClipRect(ribbon);
    renderer.drawText(Vec2{.x = labelX, .y = baseline}, title, palette.textPrimary, font);
    renderer.popClipRect();
  }

  renderer.popClipRect();
  m_viewport.render(renderer, theme);
}
} // namespace glacier
