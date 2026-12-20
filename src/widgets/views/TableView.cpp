#include "glacier/widgets/views/TableView.hpp"
#include "../core/Indicators.hpp"
#include "glacier/util/Utilities.hpp"

namespace glacier {

TableView::TableView(Widget* parent)
: Widget(parent, "TableView") {}

int TableView::visibleRowCount() const noexcept { return util::max(1, int((geometry().height - headerHeight()) / kRowHeight)); }

int TableView::firstVisibleRow() const noexcept { return util::clamp(m_firstRow, 0, util::max(0, rowCount() - visibleRowCount())); }

void TableView::scrollToRow(int row) {
  if (row < 0 || row >= rowCount()) {
    return;
  }
  m_firstRow = util::clamp(firstVisibleRow(), row - visibleRowCount() + 1, row);
  m_hoveredRow = -1;
}

bool TableView::handleWheel(float delta, Vec2 position) {
  if (!isVisible() || !isEnabled() || !geometry().contains(position) || !std::isfinite(delta) || delta == 0) {
    return false;
  }
  const int old = firstVisibleRow();
  int steps = int(util::clamp(delta, -100.f, 100.f) * 3);
  m_firstRow = util::clamp(old - (steps ? steps : (delta > 0 ? 1 : -1)), 0, util::max(0, rowCount() - visibleRowCount()));
  m_hoveredRow = rowAt(position);
  return old != m_firstRow;
}

void TableView::setSelectedRow(int row) {
  if (row >= -1 && row < rowCount() && m_selectedRow != row) {
    scrollToRow(row);
    m_selectedRow = row;
    rowSelected.emit(m_selectedRow);
  }
}

void TableView::setHoveredRow(int row) noexcept {
  if (row >= -1 && row < rowCount()) {
    m_hoveredRow = row;
  } else {
    m_hoveredRow = -1;
  }
}

int TableView::rowAt(const Vec2& p) const noexcept {
  if (!isVisible() || !isEnabled() || !util::rectContainsPoint(geometry(), p)) {
    return -1;
  }
  const float localY = p.y - (geometry().y + headerHeight());
  if (localY < 0.0f) {
    return -1;
  }
  const int row = firstVisibleRow() + static_cast<int>(util::floor(localY / kRowHeight));
  if (row >= 0 && row < rowCount()) {
    return row;
  }
  return -1;
}

bool TableView::handleClick(const Vec2& p) {
  const int row = rowAt(p);
  if (row >= 0) {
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
  m_hoveredRow = inside ? rowAt(p) : -1;
  return inside;
}

std::string_view TableView::cellText(int row, int col) const noexcept {
  if (row < 0 || row >= rowCount() || col < 0) {
    return {};
  }
  const auto& r = m_rows[static_cast<std::size_t>(row)];
  if (static_cast<std::size_t>(col) >= r.size()) {
    return {};
  }
  return r[static_cast<std::size_t>(col)];
}

Size TableView::sizeHint() const { return {320.0f, 160.0f}; }

void TableView::paint(render::Renderer& renderer, const Theme& theme) {
  const Rect& g = geometry();
  const Color border = isHovered() ? theme.palette.accent : theme.palette.border;
  renderer.drawRect(g, theme.palette.base, border, theme.metrics.cornerRadius, theme.metrics.borderWidth);
  renderer.pushClipRect(util::rectInset(g, Margins::uniform(theme.metrics.borderWidth)));

  const int numCols = util::max(1, columnCount());
  const float colW = g.width / static_cast<float>(numCols);
  const auto [headerRect, bodyRect] = util::rectSplitVertical(g, headerHeight(), 0.0f);
  if (m_headerVisible) {

    renderer.drawRectFilled(headerRect, theme.palette.surfaceHover, theme.metrics.cornerRadius - 1);
    renderer.drawRectFilled({headerRect.x, util::max(headerRect.y, headerRect.bottom() - 1.0f), headerRect.width, 1.0f}, theme.palette.border);
    for (int c = 0; c < columnCount(); ++c) {
      const Rect cellRect{headerRect.x + colW * static_cast<float>(c), headerRect.y, colW, headerRect.height};
      const Rect cellClip = util::rectInset(cellRect, Margins{6.0f, 0.0f, 4.0f, 0.0f});
      const std::string& hdr = m_headers[static_cast<std::size_t>(c)];
      renderer.pushClipRect(cellClip);
      renderer.drawText({cellClip.x, util::centerTextInRect(cellRect, renderer.measureText(hdr)).y}, hdr, theme.palette.textPrimary);
      renderer.popClipRect();
    }
  }
  const int start = firstVisibleRow();
  const int end = util::min(rowCount(), start + visibleRowCount() + 1);
  for (int r = start; r < end; ++r) {
    const float rowY = headerRect.bottom() + kRowHeight * static_cast<float>(r - start);
    const Rect rowRect{g.x + 1.0f, rowY, util::max(0.0f, g.width - 2.0f), kRowHeight};
    Color textCol = theme.palette.textSecondary;
    if (r == m_selectedRow) {
      detail::rowHighlight(renderer, rowRect, theme, true);
      textCol = theme.palette.textPrimary;
    } else if (r == m_hoveredRow) {
      detail::rowHighlight(renderer, rowRect, theme, false);
      textCol = theme.palette.textPrimary;
    } else if (r % 2 == 1) {
      renderer.drawRectFilled(util::rectInset(rowRect, Margins::uniform(1)), theme.palette.surface, theme.metrics.cornerRadius * .65f);
    }
    const auto& rowData = m_rows[static_cast<std::size_t>(r)];
    for (std::size_t c = 0; c < rowData.size() && static_cast<int>(c) < columnCount(); ++c) {
      const Rect cellRect{g.x + colW * static_cast<float>(c), rowY, colW, kRowHeight};
      const Rect cellClip = util::rectInset(cellRect, Margins{6.0f, 0.0f, 4.0f, 0.0f});
      renderer.pushClipRect(cellClip);
      renderer.drawText({cellClip.x, util::centerTextInRect(cellRect, renderer.measureText(rowData[c])).y}, rowData[c], textCol);
      renderer.popClipRect();
    }
  }
  if (rowCount() > visibleRowCount() && bodyRect.height > 0) {
    const float height = util::min(bodyRect.height, util::max(10.f, bodyRect.height * visibleRowCount() / rowCount()));
    const float y = bodyRect.y + (bodyRect.height - height) * start / (rowCount() - visibleRowCount());
    renderer.drawRectFilled({bodyRect.right() - 5, y, 3, height}, theme.palette.textDisabled, 1.5f);
  }
  renderer.popClipRect();
}

} // namespace glacier
