#include "glacier/widgets/views/DiffView.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/util/Utilities.hpp"

#include <cmath>

namespace glacier {
namespace {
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
  m_viewport.layout(area, area.width * .5f + m_gutter + m_contentWidth + kPadding * 2, m_lineHeight * float(m_diff.rows().size()));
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

bool DiffView::handleEvent(const render::InputEvent& event) {
  using enum render::InputEventType;
  if (!isVisible() || !isEnabled())
    return false;
  if (event.type == MouseMove || event.type == MouseDown)
    m_pointer = {event.x, event.y};
  if (event.type == MouseDown)
    setFocused(geometry().contains(m_pointer));
  if (event.type == FocusLost)
    setFocused(false);
  if (m_viewport.handle(event, m_pointer))
    return true;
  if (event.type == MouseDown && event.button == 1 && m_viewport.view().contains(m_pointer)) {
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
  const float half = view.width / 2;
  const auto offset = m_viewport.offset();
  const int first = int(offset.y / m_lineHeight);
  const int last = util::min(int(m_diff.rows().size()), first + int(std::ceil(view.height / m_lineHeight)) + 1);
  for (int side = 0; side < 2; ++side) {
    const float x = view.x + side * half;
    const Rect header{x, view.y - kHeader, half, kHeader};
    renderer.pushClipRect(header);
    renderer.drawRectFilled(header, palette.surface);
    const auto title = renderer.measureText(m_headers[side]);
    renderer.drawText({x + kPadding, util::centerTextInRect(header, title).y}, m_headers[side], palette.textPrimary);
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
        if (index >= 0)
          renderer.drawRectFilled({x, y, 3, m_lineHeight}, color);
        if (active) {
          const auto& change = m_diff.changes()[row.change];
          if (i == change.first)
            renderer.drawRectFilled({x, y, half, 1}, palette.accent);
          if (i == change.first + change.count - 1)
            renderer.drawRectFilled({x, y + m_lineHeight - 1, half, 1}, palette.accent);
        }
      }
      if (index < 0)
        continue;
      const auto number = std::to_string(index + 1);
      const auto size = renderer.measureText(number, font);
      const float baseline = util::centerTextInRect(cell, size).y;
      renderer.drawText({x + m_gutter - size.width - 6, baseline}, number, palette.textSecondary, font);
      if (half > m_gutter) {
        const auto text = displayLine(m_diff.line(side ? Right : Left, index));
        renderer.pushClipRect({x + m_gutter, y, half - m_gutter, m_lineHeight});
        renderer.drawText({x + m_gutter + kPadding - offset.x, baseline}, text, palette.viewText.value_or(palette.textPrimary), font);
        renderer.popClipRect();
      }
    }
    renderer.popClipRect();
  }
  renderer.drawRectFilled({view.x + half, view.y - kHeader, 1, view.height + kHeader}, palette.border);
  m_viewport.render(renderer, theme);
}
} // namespace glacier
