#include "glacier/widgets/views/DiffView.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/util/Utilities.hpp"

#include "../core/ControlArrows.hpp"
#include <cmath>

namespace glacier {
namespace {
constexpr float kButton = 20;
constexpr float kHeader = 28;
constexpr float kPadding = 8;

std::string displayLine(std::string_view line) {
  std::string out;
  out.reserve(line.size());
  for (char c : line) {
    if (c == '\t')
      out.append("    ");
    else if (c != '\r' && c != '\n')
      out.push_back(c);
  }
  return out;
}

void drawJson(render::Renderer& renderer, Vec2 position, std::string_view line, const FontDescriptor& font, const Palette& palette) {
  size_t i = 0;
  while (i < line.size()) {
    const size_t start = i;
    const auto ch = line[i++];
    Color color = palette.viewText.value_or(palette.textPrimary);
    if (ch == '"') {
      while (i < line.size()) {
        if (line[i] == '\\' && i + 1 < line.size()) {
          i += 2;
          continue;
        }
        if (line[i++] == '"')
          break;
      }
      auto next = line.find_first_not_of(" \t", i);
      color = next < line.size() && line[next] == ':' ? palette.accentHover : palette.success;
    } else if ((ch >= '0' && ch <= '9') || ch == '-') {
      while (i < line.size() && std::string_view("0123456789.+-eE").contains(line[i]))
        ++i;
      color = palette.accent;
    } else if (ch >= 'a' && ch <= 'z') {
      while (i < line.size() && line[i] >= 'a' && line[i] <= 'z')
        ++i;
      color = palette.warning;
    } else {
      while (i < line.size() && std::string_view(" \t:,[{}]").contains(line[i]))
        ++i;
    }
    const auto token = line.substr(start, i - start);
    renderer.drawText(position, token, color, font);
    position.x += renderer.measureText(token, font).width;
  }
}
} // namespace

DiffView::DiffView(Widget* parent)
: Widget(parent, "DiffView")
, m_headers{tr("Original"), tr("Modified")} {}

void DiffView::setFont(FontDescriptor font) {
  m_font = std::move(font);
  m_measure = true;
  m_reveal = true;
}

void DiffView::setTexts(std::string_view left, std::string_view right) {
  m_diff.compare(left, right);
  m_choices.assign(changeCount(), std::nullopt);
  m_press.reset();
  m_renumber = true;
  m_viewport.scrollTo(0, 0);
  m_measure = true;
  arrange();
  setCurrentChange(m_diff.changes().empty() ? -1 : 0);
}

void DiffView::setHeaders(std::string left, std::string right) { m_headers = {std::move(left), std::move(right)}; }

void DiffView::setGeometry(const Rect& bounds) {
  Widget::setGeometry(bounds);
  arrange();
}

void DiffView::arrange() {
  auto area = geometry().inset(Margins::uniform(1));
  area.y += kHeader;
  area.height = util::max(0.f, area.height - kHeader);
  float reserved = m_actions ? 2.f * area.width / 3 + 2 * kButton : area.width * .5f;
  m_viewport.layout(area, reserved + m_gutter + m_contentWidth + kPadding * 2, m_lineHeight * float(m_diff.rows().size()));
}

void DiffView::setCurrentChange(int index) {
  if (index < -1 || index >= changeCount())
    return;
  const bool changed = m_current != index;
  m_current = index;
  m_reveal = index >= 0;
  reveal();
  if (changed)
    currentChanged.emit(index);
}

void DiffView::reveal() {
  if (!m_reveal || m_measure || m_viewport.view().height <= 0 || m_current < 0)
    return;
  const auto& change = m_diff.changes()[m_current];
  const float padding = util::max(0.f, (m_viewport.view().height - m_lineHeight * change.count) / 2);
  m_viewport.scrollTo(m_viewport.offset().x, change.first * m_lineHeight - padding);
  m_reveal = false;
}

void DiffView::move(int offset) {
  if (const int count = changeCount())
    setCurrentChange(m_current < 0 ? (offset > 0 ? 0 : count - 1) : (m_current + count + offset) % count);
}

void DiffView::setChangeActionsVisible(bool visible) {
  if (m_actions == visible)
    return;
  m_actions = visible;
  m_measure = true;
  m_press.reset();
  arrange();
}

void DiffView::setResolution(int change, std::optional<LineDiff::Side> side) {
  if (change < 0 || change >= changeCount() || m_choices[change] == side)
    return;
  m_choices[change] = side;
  m_renumber = true;
}

std::optional<LineDiff::Side> DiffView::resolution(int change) const { return change >= 0 && change < changeCount() ? m_choices[change] : std::nullopt; }

void DiffView::numberResult() {
  m_result.resize(m_diff.rows().size());
  int line = 0;
  for (size_t i = 0; i < m_result.size(); ++i) {
    const auto& row = m_diff.rows()[i];
    const int index = resolution(row.change) == LineDiff::Side::Right ? row.right : row.left;
    m_result[i] = index < 0 ? -1 : line++;
  }
  m_renumber = false;
}

Rect DiffView::changeActionRect(int change, LineDiff::Side side, bool accept) const {
  if (!m_actions || change < 0 || change >= changeCount())
    return {};
  const auto view = m_viewport.view();
  const float width = view.width / 3;
  if (width < 2 * kButton)
    return {};
  const auto& block = m_diff.changes()[change];
  const float top = m_viewport.origin().y + block.first * m_lineHeight;
  const float end = top + block.count * m_lineHeight;
  if (end <= view.y || top >= view.bottom())
    return {};
  // Keep one pair of controls pinned to the first visible line of a long hunk.
  const float y = util::min(util::max(view.y, top), end - m_lineHeight);
  const bool left = side == LineDiff::Side::Left;
  const float x = left ? view.x + width - (accept ? 1 : 2) * kButton : view.x + 2 * width + (accept ? 0 : 1) * kButton;
  return {x, y, kButton, m_lineHeight};
}

std::optional<DiffView::ActionHit> DiffView::actionAt(Vec2 pos) const {
  if (!m_actions || !m_viewport.view().contains(pos))
    return {};
  int row = int((pos.y - m_viewport.origin().y) / m_lineHeight);
  if (row < 0 || row >= int(m_diff.rows().size()))
    return {};
  int change = m_diff.rows()[row].change;
  if (change < 0)
    return {};
  for (auto side : {LineDiff::Side::Left, LineDiff::Side::Right})
    for (bool accept : {false, true}) {
      auto box = changeActionRect(change, side, accept);
      if (box.width > 0 && box.contains(pos))
        return ActionHit{change, side, accept};
    }
  return {};
}

void DiffView::drawActions(render::Renderer& renderer, const Theme& theme, int change, LineDiff::Side side) {
  const auto& palette = theme.palette;
  for (bool accept : {true, false}) {
    auto button = changeActionRect(change, side, accept);
    if (button.width <= 0)
      continue;
    const bool hot = button.contains(m_pointer) && m_viewport.view().contains(m_pointer);
    const bool pressed = hot && m_press == ActionHit{change, side, accept};
    const bool chosen = resolution(change) == side;
    if (hot || pressed)
      renderer.drawRectFilled(button.inset(Margins::uniform(1)), pressed ? palette.surfaceActive : palette.surfaceHover, 3);
    const Color ink = hot ? (accept ? palette.accent : palette.danger) : chosen && accept ? palette.success : palette.textPrimary;
    const auto center = util::rectCenter(button);
    if (accept) {
      const auto dir = side == LineDiff::Side::Left ? detail::Arrow::Right : detail::Arrow::Left;
      for (float x : {-2.5f, 2.5f})
        detail::drawArrow(renderer, {center.x + x - 6, center.y - 7, 12, 14}, dir, ink);
    } else {
      renderer.drawLine({center.x - 4, center.y - 4}, {center.x + 4, center.y + 4}, ink, 1.5f);
      renderer.drawLine({center.x + 4, center.y - 4}, {center.x - 4, center.y + 4}, ink, 1.5f);
    }
  }
}

bool DiffView::handleEvent(const render::InputEvent& event) {
  using enum render::InputEventType;
  if (!isVisible() || !isEnabled())
    return false;
  if (event.type == MouseMove || event.type == MouseDown || event.type == MouseUp)
    m_pointer = {event.x, event.y};
  if (event.type == MouseDown)
    setFocused(geometry().contains(m_pointer));
  if (event.type == FocusLost)
    setFocused(false);
  if (event.type == MouseLeave || event.type == FocusLost)
    m_pointer = {-1, -1};
  if (event.type == FocusLost || event.type == MouseDown || event.type == MouseWheel || event.type == KeyEscape || (event.type == MouseMove && event.leftButtonHeld == false))
    m_press.reset();
  if (m_press && event.type == MouseUp && event.button == 1) {
    const auto hit = *m_press;
    m_press.reset();
    if (actionAt(m_pointer) == hit) {
      auto choice = hit.accept ? hit.side : hit.side == LineDiff::Side::Left ? LineDiff::Side::Right : LineDiff::Side::Left;
      setCurrentChange(hit.change);
      changeRequested.emit(hit.change, choice);
    }
    return true;
  }
  if (m_viewport.handle(event, m_pointer))
    return true;
  if (event.type == MouseDown && event.button == 1 && m_viewport.view().contains(m_pointer)) {
    if ((m_press = actionAt(m_pointer)))
      return true;
    const int row = int((m_pointer.y - m_viewport.origin().y) / m_lineHeight);
    if (row >= 0 && row < int(m_diff.rows().size()) && m_diff.rows()[row].change >= 0)
      setCurrentChange(m_diff.rows()[row].change);
    return true;
  }
  if (!isFocused() || !changeCount())
    return false;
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
  const auto& font = m_font ? *m_font : FontManager::current().defaultFont();
  if (m_measure || (!m_font && m_previousFont != font)) {
    m_previousFont = font;
    const auto digits = renderer.measureText(std::to_string(m_diff.rows().size()), font);
    m_lineHeight = util::max(18.f, digits.height + 5);
    m_gutter = util::max(36.f, digits.width + 15);
    m_contentWidth = 0;
    const auto measure = [&](std::string_view line) {
      if (line.empty() || line.size() * (4 * font.pointSize) < m_contentWidth)
        return;
      m_contentWidth = util::max(m_contentWidth, renderer.measureText(displayLine(line), font).width);
    };
    for (const auto& row : m_diff.rows()) {
      measure(m_diff.line(Left, row.left));
      if (row.change >= 0)
        measure(m_diff.line(Right, row.right));
    }
    m_measure = false;
    arrange();
    reveal();
  }
  const auto& palette = theme.palette;
  const Rect bounds = geometry();
  renderer.drawRect(bounds, palette.base, palette.border, 4, 1);
  const auto view = m_viewport.view();
  if (view.width <= 0 || view.height <= 0)
    return;
  const int columns = m_actions ? 3 : 2;
  const float width = view.width / columns;
  const auto offset = m_viewport.offset();
  const int first = int(offset.y / m_lineHeight);
  const int last = util::min(int(m_diff.rows().size()), first + int(std::ceil(view.height / m_lineHeight)) + 1);
  const float rail = m_actions && width >= 2 * kButton ? 2 * kButton : 0;
  if (m_actions && m_renumber)
    numberResult();
  for (int col = 0; col < columns; ++col) {
    const bool result = m_actions && col == 1;
    const bool right = col == columns - 1;
    const float x = view.x + col * width;
    const Rect header{x, view.y - kHeader, width, kHeader};
    renderer.pushClipRect(header);
    renderer.drawRectFilled(header, palette.surface);
    const auto label = result ? tr("Result") : m_headers[right];
    const auto title = renderer.measureText(label);
    renderer.drawText({x + kPadding, util::centerTextInRect(header, title).y}, label, palette.textPrimary);
    renderer.popClipRect();
    renderer.pushClipRect({x, view.y, width, view.height});
    const float start = x + (right ? rail : 0);
    const float end = x + width - (!col ? rail : 0);
    renderer.drawRectFilled({start, view.y, m_gutter, view.height}, palette.surface);
    if (!result && rail > 0)
      renderer.drawRectFilled({right ? x : end, view.y, rail, view.height}, palette.surface);
    for (int i = first; i < last; ++i) {
      const auto& row = m_diff.rows()[i];
      const float y = view.y + m_lineHeight * i - offset.y;
      const Rect cell{x, y, width, m_lineHeight};
      const auto selected = resolution(row.change);
      const bool fromRight = right || (result && selected == Right);
      const int index = fromRight ? row.right : row.left;
      if (row.change >= 0) {
        auto side = right ? Right : Left;
        const bool active = row.change == m_current;
        auto color = m_actions ? (selected ? palette.success : palette.danger) : (right ? palette.success : palette.danger);
        if (m_actions && selected && !result && selected != side)
          color = palette.border;
        auto fill = index < 0 ? palette.border : color;
        fill.a *= active ? .23f : .12f;
        renderer.drawRectFilled(cell, fill);
        if (index >= 0)
          renderer.drawRectFilled({x, y, 2, m_lineHeight}, color);
        if (active) {
          const auto& change = m_diff.changes()[row.change];
          if (i == change.first)
            renderer.drawRectFilled({x, y, width, 1}, palette.accent);
          if (i == change.first + change.count - 1)
            renderer.drawRectFilled({x, y + m_lineHeight - 1, width, 1}, palette.accent);
        }
      }
      if (index < 0)
        continue;
      const auto number = std::to_string((result ? m_result[i] : index) + 1);
      const auto size = renderer.measureText(number, font);
      const float baseline = util::centerTextInRect(cell, size).y;
      renderer.drawText({start + m_gutter - size.width - 6, baseline}, number, palette.textSecondary, font);
      if (end > start + m_gutter) {
        const auto text = displayLine(m_diff.line(fromRight ? Right : Left, index));
        renderer.pushClipRect({start + m_gutter, y, end - start - m_gutter, m_lineHeight});
        Vec2 position{start + m_gutter + kPadding - offset.x, baseline};
        if (m_json)
          drawJson(renderer, position, text, font, palette);
        else
          renderer.drawText(position, text, palette.viewText.value_or(palette.textPrimary), font);
        renderer.popClipRect();
      }
    }
    if (m_actions && !result) {
      for (int i = first; i < last; ++i) {
        int change = m_diff.rows()[i].change;
        if (change >= 0 && (i == first || m_diff.changes()[change].first == i))
          drawActions(renderer, theme, change, right ? Right : Left);
      }
    }
    renderer.popClipRect();
    if (col)
      renderer.drawRectFilled({x, view.y - kHeader, 1, view.height + kHeader}, palette.border);
  }
  m_viewport.render(renderer, theme);
}
} // namespace glacier
