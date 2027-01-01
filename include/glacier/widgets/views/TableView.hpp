#pragma once

#include "glacier/core/Font.hpp"
#include "glacier/core/Image.hpp"
#include "glacier/widgets/views/ViewColumns.hpp"
#include "glacier/widgets/views/ViewScrollBar.hpp"

#include "glacier/core/Signal.hpp"
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace glacier {

class TableView : public Widget {
public:
  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "TableView";
  }

  explicit TableView(Widget* parent = nullptr);

  bool setFont(const FontDescriptor& font);

  void resetFont() {
    m_font.reset();
    m_rowHeight = 22;
  }

  [[nodiscard]] float rowHeight() const noexcept {
    return m_rowHeight;
  }

  void setColumnAlignment(int column, Alignment alignment) {
    if (column >= 0 && column < columnCount()) {
      m_columns.setAlignment(column, alignment);
    }
  }

  [[nodiscard]] Alignment columnAlignment(int column) const noexcept {
    return column < columnCount() ? m_columns.alignment(column) : Alignment::Leading;
  }

  void setFirstColumnWidth(float width) {
    m_columns.setWidth(0, width);
  }

  // Zero assigns an equal share of the remaining space.
  void setColumnWidth(int column, float width) {
    if (column >= 0 && column < columnCount()) {
      m_columns.setWidth(column, width);
    }
  }

  [[nodiscard]] float columnWidth(int column) const noexcept {
    return m_columns.width(column, columnCount(), geometry().width);
  }

  void setColumnsResizable(bool on) {
    m_columns.setResizable(on);
  }

  [[nodiscard]] bool columnsResizable() const {
    return m_columns.resizable();
  }

  // Pass std::nullopt to follow changes to the application preference.
  void setColumnResizeArea(std::optional<ColumnResizeArea> area) {
    m_columns.setResizeArea(area);
  }

  [[nodiscard]] ColumnResizeArea columnResizeArea() const {
    return m_columns.resizeArea();
  }

  enum class SortOrder : std::uint8_t {
    Ascending,
    Descending,
  };

  // The owner reorders its model and restores selection by record identity.
  Signal<int, SortOrder> sortRequested;

  void setSortingEnabled(bool enabled) noexcept {
    m_sorting = enabled;
    if (!enabled) {
      cancelHeader();
    }
  }

  [[nodiscard]] bool isSortingEnabled() const noexcept {
    return m_sorting;
  }

  void setSortIndicator(int column, SortOrder order) noexcept {
    m_sortColumn = column >= 0 && column < columnCount() ? column : -1;
    m_sortOrder = order;
  }

  [[nodiscard]] int sortColumn() const noexcept {
    return m_sortColumn;
  }

  [[nodiscard]] SortOrder sortOrder() const noexcept {
    return m_sortOrder;
  }

  void setHeaderVisible(bool visible) noexcept {
    m_headerVisible = visible;
    if (!visible) {
      cancelHeader();
    }
  }

  [[nodiscard]] bool isHeaderVisible() const noexcept {
    return m_headerVisible;
  }

  void setHeaders(std::vector<std::string> headers) {
    if (headers.size() != m_headers.size()) {
      m_columns.cancel();
      cancelHeader();
      if (std::cmp_greater_equal(m_sortColumn, headers.size())) {
        m_sortColumn = -1;
      }
    }

    m_headers = std::move(headers);
  }

  struct TextRun {
    std::string text;
    std::optional<Color> color;
    float leadingSpace = 0.f;
  };

  void setCellIcon(int row, int column, Image icon);
  [[nodiscard]] const Image& cellIcon(int row, int column) const noexcept;

  // Retain semantic colors on hover and selection while keeping text legible.
  void setPreserveRunColors(bool enabled) noexcept {
    m_preserveRunColors = enabled;
  }

  [[nodiscard]] static Color readableRunColor(Color ink, Color background) noexcept;
  void setCellRuns(int row, int column, std::vector<TextRun> runs);

  // Single-choice views remain single-choice unless the owner opts in.
  void setMultiSelectionEnabled(bool enabled) noexcept {
    m_multiSelection = enabled;
    if (!enabled) {
      setSelectionRange(-1, -1);
    }
  }

  [[nodiscard]] bool isMultiSelectionEnabled() const noexcept {
    return m_multiSelection;
  }

  bool selectAll();

  void setSelectionRange(int first, int last) noexcept {
    m_selectionFirst = first;
    m_selectionLast = last;
  }

  [[nodiscard]] bool isRowSelected(int row) const noexcept {
    return row >= 0 && row < rowCount() && (!m_multiSelection || isRowEnabled(row)) && (row == m_selectedRow || (m_selectionFirst >= 0 && row >= m_selectionFirst && row <= m_selectionLast));
  }

  void addRow(std::vector<std::string> row, bool enabled = true) {
    m_rows.push_back({std::move(row), enabled, {}, {}});
  }

  [[nodiscard]] bool isRowEnabled(int row) const noexcept {
    return row >= 0 && row < rowCount() && m_rows[row].enabled;
  }

  void setCellText(int row, int column, std::string text) {
    if (row >= 0 && row < rowCount() && column >= 0 && column < int(m_rows[row].cells.size())) {
      m_rows[row].cells[column] = std::move(text);
      if (column < int(m_rows[row].runs.size())) {
        m_rows[row].runs[column].clear();
      }
    }
  }

  void clearRows() {
    setSelectionRange(-1, -1);
    m_firstRow = 0;
    m_rows.clear();
    m_hoveredRow = -1;
    setSelectedRow(-1);
  }

  [[nodiscard]] int rowCount() const noexcept {
    return static_cast<int>(m_rows.size());
  }

  [[nodiscard]] int columnCount() const noexcept {
    return static_cast<int>(m_headers.size());
  }

  [[nodiscard]] int selectedRow() const noexcept {
    return m_selectedRow;
  }

  [[nodiscard]] int hoveredRow() const noexcept {
    return m_hoveredRow;
  }

  [[nodiscard]] int visibleRowCount() const noexcept;
  [[nodiscard]] int firstVisibleRow() const noexcept;
  void scrollToRow(int row);
  bool handleScrollBarEvent(const render::InputEvent& event);
  bool handleWheel(float delta, Vec2 position);
  void setSelectedRow(int row);
  void setHoveredRow(int row) noexcept;

  void clearHover() noexcept {
    m_hoveredRow = -1;
    setHovered(false);
  }

  [[nodiscard]] Rect rowRect(int row) const noexcept {
    const auto r = geometry();
    return {r.x, r.y + headerHeight() + (row - firstVisibleRow()) * m_rowHeight, r.width, m_rowHeight};
  }

  [[nodiscard]] int rowAt(const Vec2& p) const noexcept;
  enum class DummyRowMode {
    Disabled,
    Click,
    DoubleClick
  };

  // This trailing affordance has no model index and never becomes the selection.
  void setDummyRow(DummyRowMode mode, std::string caption = {});

  [[nodiscard]] DummyRowMode dummyRowMode() const noexcept {
    return m_dummyMode;
  }

  [[nodiscard]] bool isDummyRow(int row) const noexcept {
    return row == rowCount() && m_dummyMode != DummyRowMode::Disabled;
  }

  [[nodiscard]] int displayRowCount() const noexcept {
    return rowCount() + int(m_dummyMode != DummyRowMode::Disabled);
  }

  Signal<> dummyRowActivated;
  bool handleClick(const Vec2& p, int clicks = 1);
  bool handleMouseMove(const Vec2& p);

  [[nodiscard]] std::string_view cellText(int row, int col) const noexcept;
  [[nodiscard]] Size sizeHint() const override;
  Signal<int> rowSelected;

protected:
  void paint(render::Renderer& renderer, const Theme& theme) override;

private:
  void cancelHeader() noexcept {
    m_pressedHeader = -1;
    m_hoveredHeader = -1;
  }

  [[nodiscard]] int headerAt(Vec2 point) const;
  bool handleHeader(const render::InputEvent& event);

  bool m_sorting{};
  int m_sortColumn{-1};
  SortOrder m_sortOrder{SortOrder::Ascending};
  int m_pressedHeader{-1};
  int m_hoveredHeader{-1};

  void setActiveRow(int row);
  bool m_multiSelection = false;
  DummyRowMode m_dummyMode = DummyRowMode::Disabled;
  std::string m_dummyCaption;
  bool m_headerVisible = true;
  bool m_preserveRunColors{};

  [[nodiscard]] float headerHeight() const noexcept {
    return m_headerVisible ? (m_font ? m_rowHeight : 24.f) : 0.f;
  }

  float m_rowHeight = 22;
  std::optional<FontDescriptor> m_font;

  std::vector<std::string> m_headers;
  detail::ViewColumns m_columns;
  std::vector<float> m_edges;

  struct Row {
    std::vector<std::string> cells;
    bool enabled;
    std::vector<std::vector<TextRun>> runs;
    std::vector<Image> icons;
  };

  std::vector<Row> m_rows;
  int m_selectionFirst = -1;
  int m_selectionLast = -1;
  detail::ViewScrollBar m_scroll;

  detail::ViewScrollBar::Track scrollTrack() const {
    return detail::ViewScrollBar::track(geometry(), headerHeight(), displayRowCount(), visibleRowCount());
  }

  int m_firstRow = 0;
  int m_selectedRow = -1;
  int m_hoveredRow = -1;
};

} // namespace glacier
