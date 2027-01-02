#include "glacier/layout/GridLayout.hpp"
#include "glacier/core/LayoutDirection.hpp"
#include "glacier/layout/Spring.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/util/Utilities.hpp"
#include "glacier/widgets/core/Widget.hpp"

#include <algorithm>
#include <numeric>

namespace glacier {

namespace {

bool isCellParticipating(const GridLayout::Cell& cell) noexcept {
  if (!cell.widget) {
    return false;
  }

  return cell.widget->isVisible() || cell.widget->sizePolicy().retainSizeWhenHidden();
}

} // namespace

void GridLayout::addWidget(Widget* widget) {
  addWidget(widget, 0, m_autoColumn++, 1, 1);
}

void GridLayout::addWidget(Widget* widget, int row, int column, int rowSpan, int columnSpan) {
  if (!widget || row < 0 || column < 0) {
    return;
  }

  m_cells.push_back(Cell{
      .widget = widget,
      .row = row,
      .column = column,
      .rowSpan = util::max(1, rowSpan),
      .columnSpan = util::max(1, columnSpan),
  });

  invalidate();
}

void GridLayout::setRowStretch(int row, int stretch) {
  if (row < 0) {
    return;
  }

  if (static_cast<std::size_t>(row) >= m_rowStretch.size()) {
    m_rowStretch.resize(static_cast<std::size_t>(row) + 1, 0);
  }

  m_rowStretch[static_cast<std::size_t>(row)] = util::max(0, stretch);
  invalidate();
}

void GridLayout::setColumnStretch(int column, int stretch) {
  if (column < 0) {
    return;
  }

  if (static_cast<std::size_t>(column) >= m_colStretch.size()) {
    m_colStretch.resize(static_cast<std::size_t>(column) + 1, 0);
  }

  m_colStretch[static_cast<std::size_t>(column)] = util::max(0, stretch);
  invalidate();
}

Size GridLayout::sizeHint() const {
  int rows = 0;
  int cols = 0;
  for (const auto& cell : m_cells) {
    rows = util::max(rows, cell.row + cell.rowSpan);
    cols = util::max(cols, cell.column + cell.columnSpan);
  }

  const Margins m = margins();
  if (rows == 0 || cols == 0) {
    return {m.horizontal(), m.vertical()};
  }

  std::vector<float> colWidths(static_cast<std::size_t>(cols), 0.0f);
  std::vector<float> rowHeights(static_cast<std::size_t>(rows), 0.0f);

  for (const auto& cell : m_cells) {
    if (!isCellParticipating(cell)) {
      continue;
    }

    const Size hint = cell.widget->sizeHint();
    const float w = hint.width / static_cast<float>(cell.columnSpan);
    for (int c = cell.column; c < cell.column + cell.columnSpan; ++c) {
      colWidths[static_cast<std::size_t>(c)] = util::max(colWidths[static_cast<std::size_t>(c)], w);
    }

    const float h = hint.height / static_cast<float>(cell.rowSpan);
    for (int r = cell.row; r < cell.row + cell.rowSpan; ++r) {
      rowHeights[static_cast<std::size_t>(r)] = util::max(rowHeights[static_cast<std::size_t>(r)], h);
    }
  }

  const float totalW = std::accumulate(colWidths.begin(), colWidths.end(), 0.0f) + spacing() * static_cast<float>(util::max(0, cols - 1)) + m.horizontal();
  const float totalH = std::accumulate(rowHeights.begin(), rowHeights.end(), 0.0f) + spacing() * static_cast<float>(util::max(0, rows - 1)) + m.vertical();
  return {totalW, totalH};
}

Size GridLayout::minimumSize() const {
  int rows = 0;
  int cols = 0;
  for (const auto& cell : m_cells) {
    rows = util::max(rows, cell.row + cell.rowSpan);
    cols = util::max(cols, cell.column + cell.columnSpan);
  }

  const Margins m = margins();
  if (rows == 0 || cols == 0) {
    return {m.horizontal(), m.vertical()};
  }

  std::vector<float> colMin(static_cast<std::size_t>(cols), 0.0f);
  std::vector<float> rowMin(static_cast<std::size_t>(rows), 0.0f);

  for (const auto& cell : m_cells) {
    if (!isCellParticipating(cell)) {
      continue;
    }

    const Size minHint = cell.widget->minimumSizeHint();
    const float w = minHint.width / static_cast<float>(cell.columnSpan);
    for (int c = cell.column; c < cell.column + cell.columnSpan; ++c) {
      colMin[static_cast<std::size_t>(c)] = util::max(colMin[static_cast<std::size_t>(c)], w);
    }

    const float h = minHint.height / static_cast<float>(cell.rowSpan);
    for (int r = cell.row; r < cell.row + cell.rowSpan; ++r) {
      rowMin[static_cast<std::size_t>(r)] = util::max(rowMin[static_cast<std::size_t>(r)], h);
    }
  }

  const float totalW = std::accumulate(colMin.begin(), colMin.end(), 0.0f) + spacing() * static_cast<float>(util::max(0, cols - 1)) + m.horizontal();
  const float totalH = std::accumulate(rowMin.begin(), rowMin.end(), 0.0f) + spacing() * static_cast<float>(util::max(0, rows - 1)) + m.vertical();
  return {totalW, totalH};
}

Size GridLayout::maximumSize() const {
  return {100000.0f, 100000.0f};
}

std::uint8_t GridLayout::expandingDirections() const noexcept {
  std::uint8_t dirs = 0;
  for (const auto& cell : m_cells) {
    if (isCellParticipating(cell)) {
      dirs |= cell.widget->sizePolicy().expandingDirections();
    }
  }

  for (int s : m_colStretch) {
    if (s > 0) {
      dirs |= SizePolicy::skHorizontalDirection;
      break;
    }
  }

  for (int s : m_rowStretch) {
    if (s > 0) {
      dirs |= SizePolicy::skVerticalDirection;
      break;
    }
  }

  return dirs;
}

void GridLayout::setGeometry(const Rect& bounds) {
  const bool rtl = isRightToLeft();
  int rows = 0;
  int cols = 0;
  for (const auto& cell : m_cells) {
    rows = util::max(rows, cell.row + cell.rowSpan);
    cols = util::max(cols, cell.column + cell.columnSpan);
  }

  if (rows == 0 || cols == 0) {
    markClean();
    return;
  }

  std::vector<int> colStretch(static_cast<std::size_t>(cols), 0);
  for (int c = 0; c < cols; ++c) {
    if (static_cast<std::size_t>(c) < m_colStretch.size()) {
      colStretch[static_cast<std::size_t>(c)] = m_colStretch[static_cast<std::size_t>(c)];
    }
  }

  std::vector<int> rowStretch(static_cast<std::size_t>(rows), 0);
  for (int r = 0; r < rows; ++r) {
    if (static_cast<std::size_t>(r) < m_rowStretch.size()) {
      rowStretch[static_cast<std::size_t>(r)] = m_rowStretch[static_cast<std::size_t>(r)];
    }
  }

  std::vector<float> colWidths(static_cast<std::size_t>(cols), 0.0f);
  std::vector<float> rowHeights(static_cast<std::size_t>(rows), 0.0f);
  std::vector<int> springColumns, springRows;
  std::vector<float> colMin(cols);
  std::vector<float> rowMin(rows);
  std::vector<bool> colExpand(static_cast<std::size_t>(cols), false);
  std::vector<bool> rowExpand(static_cast<std::size_t>(rows), false);
  std::vector<bool> colGrow(static_cast<std::size_t>(cols), false);
  std::vector<bool> rowGrow(static_cast<std::size_t>(rows), false);
  for (const auto& cell : m_cells) {
    if (!isCellParticipating(cell)) {
      continue;
    }

    const Size hint = cell.widget->sizeHint();
    const SizePolicy policy = cell.widget->sizePolicy();
    if (auto* spring = dynamic_cast<Spring*>(cell.widget)) {
      const bool horizontal = cols > 1 && (rows == 1 || hint.width >= hint.height);
      auto& weights = horizontal ? springColumns : springRows;
      if (weights.empty()) {
        weights.resize(horizontal ? cols : rows);
      }

      const auto track = horizontal ? cell.column : cell.row;
      weights[track] = util::max(weights[track], spring->weight());
    }

    const auto minimum = cell.widget->minimumSize();
    const float w = hint.width / static_cast<float>(cell.columnSpan);
    for (int c = cell.column; c < cell.column + cell.columnSpan; ++c) {
      const auto idx = static_cast<std::size_t>(c);
      colMin[idx] = util::max(colMin[idx], minimum.width / cell.columnSpan);
      colWidths[idx] = util::max(colWidths[idx], util::max(w, colMin[idx]));
      colExpand[idx] = colExpand[idx] || policy.wantsToExpand(Orientation::Horizontal);
      colGrow[idx] = colGrow[idx] || policy.canGrow(Orientation::Horizontal);
      if (colStretch[idx] == 0 && policy.horizontalStretch() > 0) {
        colStretch[idx] = policy.horizontalStretch();
      }
    }

    const float h = hint.height / static_cast<float>(cell.rowSpan);
    for (int r = cell.row; r < cell.row + cell.rowSpan; ++r) {
      const auto idx = static_cast<std::size_t>(r);
      rowMin[idx] = util::max(rowMin[idx], minimum.height / cell.rowSpan);
      rowHeights[idx] = util::max(rowHeights[idx], util::max(h, rowMin[idx]));
      rowExpand[idx] = rowExpand[idx] || policy.wantsToExpand(Orientation::Vertical);
      rowGrow[idx] = rowGrow[idx] || policy.canGrow(Orientation::Vertical);
      if (rowStretch[idx] == 0 && policy.verticalStretch() > 0) {
        rowStretch[idx] = policy.verticalStretch();
      }
    }
  }

  const auto distributeExtra = [](std::vector<float>& sizes, const std::vector<int>& stretches, const std::vector<bool>& expands, const std::vector<bool>& grows, float extra) {
    if (extra <= 0.0f) {
      return;
    }

    bool hasExplicitStretch = false;
    bool hasExpanding = false;
    for (std::size_t i = 0; i < sizes.size(); ++i) {
      if (stretches[i] > 0) {
        hasExplicitStretch = true;
      }

      if (expands[i]) {
        hasExpanding = true;
      }
    }

    int weightSum = 0;
    for (std::size_t i = 0; i < sizes.size(); ++i) {
      const bool eligible = hasExplicitStretch ? (stretches[i] > 0) : hasExpanding ? expands[i] : grows[i];
      if (eligible) {
        weightSum += (stretches[i] > 0) ? stretches[i] : 1;
      }
    }

    if (weightSum <= 0) {
      return;
    }

    for (std::size_t i = 0; i < sizes.size(); ++i) {
      const bool eligible = hasExplicitStretch ? (stretches[i] > 0) : hasExpanding ? expands[i] : grows[i];
      if (eligible) {
        const int w = (stretches[i] > 0) ? stretches[i] : 1;
        sizes[i] += extra * (static_cast<float>(w) / static_cast<float>(weightSum));
      }
    }
  };

  // Only shrink the part of each track above its explicit minimum. Otherwise
  // a fixed widget extends into the next column or row in a narrow viewport.
  const auto fitShrink = [](std::vector<float>& sizes, const std::vector<float>& minimum, float deficit) {
    float shrinkable = 0;
    for (size_t i = 0; i < sizes.size(); ++i) {
      shrinkable += sizes[i] - minimum[i];
    }

    if (shrinkable <= 0) {
      return;
    }

    const float fraction = util::min(1.f, deficit / shrinkable);
    for (size_t i = 0; i < sizes.size(); ++i) {
      sizes[i] -= (sizes[i] - minimum[i]) * fraction;
    }
  };

  const Rect inner = util::rectInset(bounds, margins());
  const float colGap = spacing() * static_cast<float>(util::max(0, cols - 1));
  const float usedW = std::accumulate(colWidths.begin(), colWidths.end(), 0.0f) + colGap;
  if (inner.width >= usedW) {
    distributeExtra(colWidths, springColumns.empty() ? colStretch : springColumns, colExpand, colGrow, inner.width - usedW);
  } else {
    fitShrink(colWidths, colMin, usedW - inner.width);
  }

  const float rowGap = spacing() * static_cast<float>(util::max(0, rows - 1));
  const float usedH = std::accumulate(rowHeights.begin(), rowHeights.end(), 0.0f) + rowGap;
  if (inner.height >= usedH) {
    distributeExtra(rowHeights, springRows.empty() ? rowStretch : springRows, rowExpand, rowGrow, inner.height - usedH);
  } else {
    fitShrink(rowHeights, rowMin, usedH - inner.height);
  }

  std::vector<float> colX(static_cast<std::size_t>(cols), inner.x);
  for (int c = 1; c < cols; ++c) {
    colX[static_cast<std::size_t>(c)] = colX[static_cast<std::size_t>(c - 1)] + colWidths[static_cast<std::size_t>(c - 1)] + spacing();
  }

  std::vector<float> rowY(static_cast<std::size_t>(rows), inner.y);
  for (int r = 1; r < rows; ++r) {
    rowY[static_cast<std::size_t>(r)] = rowY[static_cast<std::size_t>(r - 1)] + rowHeights[static_cast<std::size_t>(r - 1)] + spacing();
  }

  for (const auto& cell : m_cells) {
    if (!cell.widget || !cell.widget->isVisible()) {
      continue;
    }

    float cellW = spacing() * static_cast<float>(cell.columnSpan - 1);
    for (int c = cell.column; c < cell.column + cell.columnSpan; ++c) {
      cellW += colWidths[static_cast<std::size_t>(c)];
    }

    float cellH = spacing() * static_cast<float>(cell.rowSpan - 1);
    for (int r = cell.row; r < cell.row + cell.rowSpan; ++r) {
      cellH += rowHeights[static_cast<std::size_t>(r)];
    }

    const Size hint = cell.widget->sizeHint();
    const SizePolicy policy = cell.widget->sizePolicy();
    const auto minimum = cell.widget->minimumSize();
    const float w = (cell.hAlign == Alignment::Stretch && policy.canGrow(Orientation::Horizontal)) ? cellW : util::min(hint.width, cellW);
    const float h = (cell.vAlign == Alignment::Stretch && policy.canGrow(Orientation::Vertical)) ? cellH : util::min(hint.height, cellH);

    const auto size = Size{w, h}.expandedTo(minimum).boundedTo(cell.widget->maximumSize());
    const float cellX = colX[static_cast<std::size_t>(cell.column)];
    const float cellY = rowY[static_cast<std::size_t>(cell.row)];
    cell.widget->setGeometry(visualRect({.x = cellX, .y = cellY, .width = size.width, .height = size.height}, bounds, rtl));
  }

  markClean();
}

} // namespace glacier
