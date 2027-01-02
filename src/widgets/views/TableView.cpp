#include "glacier/widgets/views/TableView.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Utilities.hpp"
#include "widgets/core/ControlArrows.hpp"
#include "widgets/core/Indicators.hpp"

#include <utility>

namespace glacier {

TableView::TableView(Widget* parent)
: Widget(parent, "TableView") {}

bool TableView::setFont(const FontDescriptor& font) {
  auto& manager = FontManager::current();
  if (!manager.findFont(font.family, font.weight, font.italic) || !(font.pointSize >= 1 && font.pointSize <= 256)) {
    return false;
  }

  m_font = font;
  m_rowHeight = util::max(16.f, manager.metrics(font).lineHeight + 3);
  scrollToRow(m_selectedRow);
  return true;
}

int TableView::visibleRowCount() const noexcept {
  return util::max(1, int((geometry().height - headerHeight()) / m_rowHeight));
}

int TableView::firstVisibleRow() const noexcept {
  return util::clamp(m_firstRow, 0, util::max(0, displayRowCount() - visibleRowCount()));
}

void TableView::scrollToRow(int row) {
  if (row < 0 || row >= displayRowCount()) {
    return;
  }

  m_firstRow = util::clamp(firstVisibleRow(), row - visibleRowCount() + 1, row);
  m_hoveredRow = -1;
}

int TableView::headerAt(Vec2 point) const {
  const auto bounds = geometry();
  if (!bounds.contains(point) || point.y >= bounds.y + headerHeight() || m_columns.overDivider(bounds, columnCount(), point)) {
    return -1;
  }

  float edge = bounds.x;
  for (int column = 0; column < columnCount(); ++column) {
    edge += columnWidth(column);
    if (point.x < edge) {
      return column;
    }
  }

  return -1;
}

bool TableView::handleHeader(const render::InputEvent& event) {
  using enum render::InputEventType;
  if (event.type == FocusLost || event.type == MouseLeave || event.type == KeyEscape) {
    cancelHeader();
    return false;
  }

  if (event.type == MouseMove) {
    m_hoveredHeader = headerAt({.x = event.x, .y = event.y});
    if (m_hoveredHeader != m_pressedHeader || event.leftButtonHeld == false) {
      m_pressedHeader = -1;
    }

    return m_pressedHeader >= 0;
  }

  if (event.button != 1 || (event.type != MouseDown && event.type != MouseUp)) {
    return false;
  }

  m_hoveredHeader = headerAt({.x = event.x, .y = event.y});
  if (event.type == MouseDown) {
    m_pressedHeader = event.clicks > 1 ? -1 : m_hoveredHeader;
    return m_hoveredHeader >= 0;
  }

  const int pressed = std::exchange(m_pressedHeader, -1);
  if (pressed >= 0 && m_hoveredHeader == pressed) {
    const bool reverse = pressed == m_sortColumn && m_sortOrder == SortOrder::Ascending;
    setSortIndicator(pressed, reverse ? SortOrder::Descending : SortOrder::Ascending);
    sortRequested.emit(pressed, m_sortOrder);
  }

  return pressed >= 0;
}

bool TableView::handleScrollBarEvent(const render::InputEvent& event) {
  if (!isEnabled() || !isVisible()) {
    m_scroll = {};
    m_columns.cancel();
    cancelHeader();
    return false;
  }

  const auto g = geometry();
  if (m_columns.handle(g, headerHeight(), columnCount(), event)) {
    cancelHeader();
    return true;
  }

  if (m_sorting && m_headerVisible && handleHeader(event)) {
    return true;
  }

  int first = firstVisibleRow();
  if (!m_scroll.handle(scrollTrack(), event, first)) {
    return false;
  }

  m_firstRow = first;
  m_hoveredRow = -1;
  return true;
}

bool TableView::handleWheel(float delta, Vec2 position) {
  if (!isVisible() || !isEnabled() || !geometry().contains(position) || !std::isfinite(delta) || delta == 0) {
    return false;
  }

  const int old = firstVisibleRow();
  int steps = int(util::clamp(delta, -100.f, 100.f) * 3);
  m_firstRow = util::clamp(old - (steps ? steps : (delta > 0 ? 1 : -1)), 0, util::max(0, displayRowCount() - visibleRowCount()));
  setHoveredRow(rowAt(position));
  return old != m_firstRow;
}

void TableView::setCellIcon(int row, int column, Image icon) {
  if (row < 0 || row >= rowCount() || column < 0 || column >= int(m_rows[row].cells.size())) {
    return;
  }

  auto& icons = m_rows[row].icons;
  if (column >= int(icons.size())) {
    if (icon.isNull()) {
      return;
    }

    icons.resize(column + 1);
  }

  icons[column] = std::move(icon);
}

const Image& TableView::cellIcon(int row, int column) const noexcept {
  static const Image skEmpty;
  if (row < 0 || row >= rowCount() || column < 0 || column >= int(m_rows[row].icons.size())) {
    return skEmpty;
  }

  return m_rows[row].icons[column];
}

Color TableView::readableRunColor(Color ink, Color background) noexcept {
  constexpr float minimum = 4.5f;
  if (util::colorContrastRatio(ink, background) >= minimum) {
    return ink;
  }

  // Find the smallest tint or shade that reaches the contrast target.
  const auto black = Color::fromHex(0, ink.a);
  const auto white = Color::fromHex(0xffffff, ink.a);
  const auto end = util::colorContrastRatio(black, background) > util::colorContrastRatio(white, background) ? black : white;
  float low = 0;
  float high = 1;
  for (int i = 0; i < 8; ++i) {
    const float middle = (low + high) * .5f;
    if (util::colorContrastRatio(util::colorLerp(ink, end, middle), background) < minimum) {
      low = middle;
    } else {
      high = middle;
    }
  }

  return util::colorLerp(ink, end, high);
}

void TableView::setCellRuns(int row, int column, std::vector<TextRun> runs) {
  if (row < 0 || row >= rowCount() || column < 0 || column >= int(m_rows[row].cells.size())) {
    return;
  }

  auto& item = m_rows[row];
  item.runs.resize(item.cells.size());
  auto& text = item.cells[column];
  text.clear();
  for (const auto& run : runs) {
    text += run.text;
  }

  item.runs[column] = std::move(runs);
}

bool TableView::selectAll() {
  if (!m_multiSelection || !isEnabled() || !isVisible()) {
    return false;
  }

  int row = m_selectedRow;
  if (!isRowEnabled(row)) {
    row = 0;
    while (row < rowCount() && !isRowEnabled(row)) {
      ++row;
    }

    if (row == rowCount()) {
      return false;
    }
  }

  setSelectionRange(0, rowCount() - 1);
  setActiveRow(row);
  return true;
}

void TableView::setSelectedRow(int row) {
  if (row != -1 && !isRowEnabled(row)) {
    return;
  }

  if (m_multiSelection) {
    setSelectionRange(-1, -1);
  }

  setActiveRow(row);
}

void TableView::setActiveRow(int row) {
  if (m_selectedRow != row) {
    scrollToRow(row);
    m_selectedRow = row;
    rowSelected.emit(m_selectedRow);
  }
}

void TableView::setHoveredRow(int row) noexcept {
  if (row == -1 || isRowEnabled(row) || isDummyRow(row)) {
    m_hoveredRow = row;
  } else {
    m_hoveredRow = -1;
  }
}

int TableView::rowAt(const Vec2& p) const noexcept {
  if (scrollTrack().bounds.contains(p)) {
    return -1;
  }

  if (!isVisible() || !isEnabled() || !util::rectContainsPoint(geometry(), p)) {
    return -1;
  }

  const float localY = p.y - (geometry().y + headerHeight());
  if (localY < 0.0f) {
    return -1;
  }

  const int row = firstVisibleRow() + static_cast<int>(util::floor(localY / m_rowHeight));
  if (row >= 0 && row < displayRowCount()) {
    return row;
  }

  return -1;
}

void TableView::setDummyRow(DummyRowMode mode, std::string caption) {
  if (isDummyRow(m_hoveredRow)) {
    m_hoveredRow = -1;
  }

  m_dummyMode = mode;
  m_dummyCaption = std::move(caption);
  m_firstRow = firstVisibleRow();
  updateGeometry();
}

bool TableView::handleClick(const Vec2& p, int clicks) {
  const int row = rowAt(p);
  if (isDummyRow(row)) {
    if ((m_dummyMode == DummyRowMode::Click && clicks <= 1) || (m_dummyMode == DummyRowMode::DoubleClick && clicks == 2)) {
      dummyRowActivated.emit();
    }

    return true;
  }

  if (isRowEnabled(row)) {
    setSelectedRow(row);
    return true;
  }

  return false;
}

bool TableView::handleMouseMove(const Vec2& p) {
  if (!isVisible() || !isEnabled()) {
    m_hoveredRow = -1;
    setHovered(false);
    return false;
  }

  const bool inside = util::rectContainsPoint(geometry(), p);
  setHovered(inside);
  setHoveredRow(inside ? rowAt(p) : -1);
  return inside;
}

std::string_view TableView::cellText(int row, int col) const noexcept {
  if (row < 0 || row >= rowCount() || col < 0) {
    return {};
  }

  const auto& r = m_rows[row].cells;
  if (static_cast<std::size_t>(col) >= r.size()) {
    return {};
  }

  return r[static_cast<std::size_t>(col)];
}

Size TableView::sizeHint() const {
  return {320.0f, 160.0f};
}

void TableView::paint(render::Renderer& renderer, const Theme& theme) {
  const Rect& g = geometry();
  const Color border = isHovered() ? theme.palette.hoverBorder.value_or(theme.palette.accent) : theme.palette.border;
  renderer.drawRect(g, theme.palette.base, border, theme.metrics.cornerRadius, theme.metrics.borderWidth);
  renderer.pushClipRect(util::rectInset(g, Margins::uniform(theme.metrics.borderWidth)));

  const auto measure = [&](std::string_view text) {
    return m_font ? renderer.measureText(text, *m_font) : renderer.measureText(text);
  };

  const auto draw = [&](Vec2 pos, std::string_view text, Color color) {
    if (m_font) {
      renderer.drawText(pos, text, color, *m_font);
    } else {
      renderer.drawText(pos, text, color);
    }
  };

  constexpr float arrowWidth = 14.F;
  m_columns.fit([&](int column) {
    float width = measure(m_headers[column]).width;
    if (m_sorting) {
      width += arrowWidth;
    }

    for (const auto& row : m_rows) {
      if (column < int(row.cells.size())) {
        width = util::max(width, measure(row.cells[column]).width + (column < int(row.icons.size()) && !row.icons[column].isNull() ? m_rowHeight : 0.f));
      }
    }

    return width + 14;
  });

  auto& edges = m_edges;
  edges.clear();
  edges.reserve(columnCount() + 1);
  edges.push_back(g.x);
  for (int i = 0; i < columnCount(); ++i) {
    edges.push_back(edges.back() + columnWidth(i));
  }

  const auto cell = [&](int column, float y, float height) {
    return Rect{edges[column], y, edges[column + 1] - edges[column], height};
  };

  const auto alignedX = [this](int column, const Rect& area, float width) {
    const auto extra = util::max(0.f, area.width - width);
    switch (columnAlignment(column)) {
    case Alignment::Center:
      return area.x + .5f * extra;
    case Alignment::Trailing:
      return area.x + extra;
    default:
      return area.x;
    }
  };

  const auto [headerRect, bodyRect] = util::rectSplitVertical(g, headerHeight(), 0.0f);
  if (m_headerVisible) {

    renderer.drawRectFilled(headerRect, theme.palette.surfaceHover, theme.metrics.cornerRadius - 1);
    renderer.drawRectFilled({headerRect.x, util::max(headerRect.y, headerRect.bottom() - 1.0f), headerRect.width, 1.0f}, theme.palette.border);
    for (int c = 0; c < columnCount(); ++c) {
      const Rect cellRect = cell(c, headerRect.y, headerRect.height);
      auto ink = theme.palette.textPrimary;
      if (m_sorting && c == m_hoveredHeader) {
        const bool pressed = c == m_pressedHeader;
        detail::rowHighlight(renderer, cellRect, theme, pressed);
        if (pressed && theme.palette.systemColors) {
          ink = theme.palette.accentText;
        }
      }

      const bool sorted = m_sorting && c == m_sortColumn && cellRect.width >= arrowWidth;
      if (sorted) {
        const Rect arrow{.x = cellRect.right() - arrowWidth, .y = cellRect.y, .width = arrowWidth, .height = cellRect.height};
        detail::drawArrow(renderer, arrow, m_sortOrder == SortOrder::Ascending ? detail::Arrow::Up : detail::Arrow::Down, ink);
      }

      const Rect cellClip = util::rectInset(cellRect, Margins{.left = 6.F, .right = sorted ? arrowWidth : 4.F});
      const std::string& hdr = m_headers[static_cast<std::size_t>(c)];
      renderer.pushClipRect(cellClip);
      const auto size = measure(hdr);
      const Vec2 origin{.x = alignedX(c, cellClip, size.width), .y = util::centerTextInRect(cellRect, size).y};
      draw(origin, hdr, ink);
      renderer.popClipRect();
    }
  }

  const int start = firstVisibleRow();
  const int end = util::min(displayRowCount(), start + visibleRowCount() + 1);
  for (int r = start; r < end; ++r) {
    const float rowY = headerRect.bottom() + m_rowHeight * static_cast<float>(r - start);
    const Rect rowRect{g.x + 1.0f, rowY, util::max(0.0f, g.width - 2.0f), m_rowHeight};
    auto background = theme.palette.base;
    Color textCol = theme.palette.viewText.value_or(theme.palette.textSecondary);
    if (isRowSelected(r)) {
      background = detail::rowHighlight(renderer, rowRect, theme, true);
      textCol = theme.palette.systemColors ? theme.palette.accentText : theme.palette.textPrimary;
    } else if (r == m_hoveredRow) {
      background = detail::rowHighlight(renderer, rowRect, theme, false);
      textCol = theme.palette.viewText.value_or(theme.palette.textPrimary);
    } else if (r % 2 == 1) {
      background = theme.palette.alternateBase.value_or(theme.palette.surface);
      renderer.drawRectFilled(util::rectInset(rowRect, Margins::uniform(1)), background, theme.metrics.cornerRadius * .65f);
    }

    if (isDummyRow(r)) {
      const auto size = measure(m_dummyCaption);
      draw({rowRect.x + 6, util::centerTextInRect(rowRect, size).y}, m_dummyCaption, isEnabled() ? theme.palette.textSecondary : theme.palette.textDisabled);
      continue;
    }

    if (!isRowEnabled(r)) {
      textCol = theme.palette.textDisabled;
    }

    const auto& rowData = m_rows[r].cells;
    for (std::size_t c = 0; c < rowData.size() && static_cast<int>(c) < columnCount(); ++c) {
      const Rect cellRect = cell(static_cast<int>(c), rowY, m_rowHeight);
      Rect cellClip = util::rectInset(cellRect, Margins{6.0f, 0.0f, 4.0f, 0.0f});
      const auto& icon = cellIcon(r, int(c));
      if (!icon.isNull()) {
        const float side = util::min(cellClip.width, m_rowHeight - 4);
        if (side <= 0) {
          continue;
        }

        const auto size = icon.fittedSize({side, side});
        renderer.drawImage({cellClip.x + (side - size.width) * .5f, rowY + (m_rowHeight - size.height) * .5f, size.width, size.height}, icon, isEnabled() && isRowEnabled(r) ? 1.f : .4f);
        if (cellClip.width <= side + 5) {
          continue;
        }

        cellClip.x += side + 5;
        cellClip.width -= side + 5;
      }

      renderer.pushClipRect(cellClip);
      const auto& runs = m_rows[r].runs;
      if (c < runs.size() && !runs[c].empty()) {
        float width = 0;
        if (columnAlignment(int(c)) != Alignment::Leading) {
          for (const auto& run : runs[c]) {
            width += util::max(0.f, run.leadingSpace) + measure(run.text).width;
          }
        }

        float x = alignedX(int(c), cellClip, width);
        for (const auto& run : runs[c]) {
          x += util::max(0.f, run.leadingSpace);
          if (x >= cellClip.right()) {
            break;
          }

          const auto size = measure(run.text);
          auto color = textCol;
          if (isRowEnabled(r) && run.color) {
            if (m_preserveRunColors) {
              color = readableRunColor(*run.color, background);
            } else if (!isRowSelected(r)) {
              color = *run.color;
            }
          }

          draw({x, util::centerTextInRect(cellRect, size).y}, run.text, color);
          x += size.width;
        }
      } else {
        const auto size = measure(rowData[c]);
        draw({alignedX(int(c), cellClip, size.width), util::centerTextInRect(cellRect, size).y}, rowData[c], textCol);
      }

      renderer.popClipRect();
    }
  }

  float dividerX = g.x;
  for (int column = 0; column + 1 < columnCount(); ++column) {
    dividerX += columnWidth(column);
    m_columns.paintDivider(renderer, theme, column, dividerX, g, theme.palette.border);
  }

  m_scroll.paint(renderer, theme, scrollTrack(), firstVisibleRow());
  renderer.popClipRect();
}

} // namespace glacier
