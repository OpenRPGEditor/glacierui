#pragma once

#include "glacier/core/Image.hpp"
#include "glacier/widgets/views/ViewColumns.hpp"
#include "glacier/widgets/views/ViewScrollBar.hpp"

#include <chrono>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace glacier {

struct TreeNode {
  std::string label;
  bool expanded = true;
  std::vector<TreeNode> children;
  // The label occupies column zero. Additional cells follow it in header order.
  std::vector<std::string> columns;
  std::vector<std::optional<Color>> columnColors;
  // Column zero, after the disclosure arrow on branch nodes.
  Image icon{};
  bool draggable{true};
  std::optional<Color> labelColor;
};

class TreeView : public Widget {
public:
  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "TreeView";
  }

  explicit TreeView(Widget* parent = nullptr);

  static constexpr float skRowHeight = 20.0f;

  enum class BranchLines {
    None,
    Solid,
    Dotted
  };

  void setBranchRadius(float radius) noexcept;

  [[nodiscard]] float branchRadius() const noexcept {
    return m_branchRadius;
  }

  void setBranchLines(BranchLines lines) noexcept {
    m_lines = lines;
  }

  [[nodiscard]] BranchLines branchLines() const noexcept {
    return m_lines;
  }

  void setHeaders(std::vector<std::string> headers) {
    if (headers.size() != m_headers.size()) {
      m_columns.cancel();
    }

    m_headers = std::move(headers);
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
    return m_columns.width(column, columnCount(), geometry().width - 4);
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

  [[nodiscard]] int columnCount() const noexcept {
    return m_headers.empty() ? 1 : static_cast<int>(m_headers.size());
  }

  [[nodiscard]] std::string_view cellText(int row, int column) const noexcept;
  [[nodiscard]] Rect rowRect(int row) const noexcept;
  [[nodiscard]] int rowCount() const noexcept;
  [[nodiscard]] int visibleRowCount() const noexcept;
  [[nodiscard]] int firstVisibleRow() const noexcept;
  void scrollToRow(int row);
  void centerRow(int row);

  // Requests use the visible rows before the move. The owner changes its
  // model and can rebuild the view synchronously from the signal.
  enum class DropPosition {
    Before,
    Into,
    After
  };

  struct Drop {
    int source;
    int target;
    DropPosition position;
    bool operator==(const Drop&) const = default;
  };

  void setDragDropEnabled(bool enabled) {
    m_dragEnabled = enabled;
    if (!enabled) {
      cancelDrag();
    }
  }

  [[nodiscard]] bool dragDropEnabled() const noexcept {
    return m_dragEnabled;
  }

  void setDropValidator(std::function<bool(Drop)> validate) {
    m_validate = std::move(validate);
  }

  [[nodiscard]] bool isDragging() const noexcept {
    return m_drag.active;
  }

  [[nodiscard]] std::optional<Drop> dropTarget() const noexcept {
    return m_drag.target;
  }

  void cancelDrag() noexcept {
    m_drag = {};
  }

  Signal<Drop> moveRequested;

  bool handleScrollBarEvent(const render::InputEvent& event);
  bool handleWheel(float delta, Vec2 position);
  bool handleEvent(const render::InputEvent& event);
  void setExpanded(int row, bool expanded);
  void clear();
  Signal<int, bool> expansionChanged;

  TreeNode& addRootItem(std::string label, Image icon = {});

  [[nodiscard]] std::vector<TreeNode>& roots() noexcept {
    return m_roots;
  }

  [[nodiscard]] int selectedRow() const noexcept {
    return m_selectedRow;
  }

  [[nodiscard]] int hoveredRow() const noexcept {
    return m_hoveredRow;
  }

  [[nodiscard]] std::string_view rowLabel(int targetRow) const noexcept;
  [[nodiscard]] int rowAt(const Vec2& pos) const noexcept;
  bool handleClick(const Vec2& pos);
  bool handleMouseMove(const Vec2& pos);

  void clearHover() noexcept {
    m_hoveredRow = -1;
    setHovered(false);
  }

  void setSelectedRow(int row);

  [[nodiscard]] Size sizeHint() const override;
  Signal<int> selectionChanged;

protected:
  void paint(render::Renderer& renderer, const Theme& theme) override;

private:
  float headerHeight() const noexcept {
    return m_headers.empty() ? 4.f : 24.f;
  }

  std::vector<std::string> m_headers;
  detail::ViewColumns m_columns;
  detail::ViewScrollBar m_scroll;

  detail::ViewScrollBar::Track scrollTrack() const {
    return detail::ViewScrollBar::track(geometry(), headerHeight(), rowCount(), visibleRowCount());
  }

  using Clock = std::chrono::steady_clock;

  struct Drag {
    int source{-1};
    Vec2 start{};
    bool active{};
    std::optional<Drop> target;
    Clock::time_point nextScroll{};
  };

  bool handleDrag(const render::InputEvent& event);
  void updateDropTarget();
  void paintDrag(render::Renderer& renderer, const Theme& theme) const;
  Drag m_drag;
  bool m_dragEnabled{};
  std::function<bool(Drop)> m_validate;
  int m_firstRow{};
  Vec2 m_pointer{};
  float m_branchRadius = 0.f;
  BranchLines m_lines = BranchLines::None;
  std::vector<TreeNode> m_roots;
  int m_selectedRow = -1;
  int m_hoveredRow = -1;
};

} // namespace glacier
