#pragma once

#include "glacier/core/Image.hpp"
#include "glacier/widgets/views/ViewScrollBar.hpp"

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
  // Leaf icon in column zero. Branches retain their disclosure arrow.
  Image icon{};
};

class TreeView : public Widget {
public:
  [[nodiscard]] std::string_view styleType() const noexcept override { return "TreeView"; }

  explicit TreeView(Widget* parent = nullptr);

  static constexpr float kRowHeight = 20.0f;

  enum class BranchLines { None, Solid, Dotted };
  void setBranchRadius(float radius) noexcept;

  [[nodiscard]] float branchRadius() const noexcept { return m_branchRadius; }

  void setBranchLines(BranchLines lines) noexcept { m_lines = lines; }

  [[nodiscard]] BranchLines branchLines() const noexcept { return m_lines; }

  void setHeaders(std::vector<std::string> headers) { m_headers = std::move(headers); }
  void setFirstColumnWidth(float width) noexcept { setColumnWidth(0, width); }
  void setColumnWidth(int column, float width);
  [[nodiscard]] float columnWidth(int column) const noexcept;
  [[nodiscard]] int columnCount() const noexcept { return m_headers.empty() ? 1 : static_cast<int>(m_headers.size()); }
  [[nodiscard]] std::string_view cellText(int row, int column) const noexcept;
  [[nodiscard]] Rect rowRect(int row) const noexcept;
  [[nodiscard]] int rowCount() const noexcept;
  [[nodiscard]] int visibleRowCount() const noexcept;
  [[nodiscard]] int firstVisibleRow() const noexcept;
  void scrollToRow(int row);
  bool handleScrollBarEvent(const render::InputEvent& event);
  bool handleWheel(float delta, Vec2 position);
  bool handleEvent(const render::InputEvent& event);
  void setExpanded(int row, bool expanded);
  void clear();
  Signal<int, bool> expansionChanged;

  TreeNode& addRootItem(std::string label, Image icon = {});

  [[nodiscard]] std::vector<TreeNode>& roots() noexcept { return m_roots; }

  [[nodiscard]] int selectedRow() const noexcept { return m_selectedRow; }

  [[nodiscard]] int hoveredRow() const noexcept { return m_hoveredRow; }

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
  float headerHeight() const noexcept { return m_headers.empty() ? 4.f : 24.f; }
  std::vector<std::string> m_headers;
  std::vector<float> m_widths;
  detail::ViewScrollBar m_scroll;
  detail::ViewScrollBar::Track scrollTrack() const { return detail::ViewScrollBar::track(geometry(), headerHeight(), rowCount(), visibleRowCount()); }
  int m_firstRow{};
  Vec2 m_pointer{};
  float m_branchRadius = 0.f;
  BranchLines m_lines = BranchLines::None;
  std::vector<TreeNode> m_roots;
  int m_selectedRow = -1;
  int m_hoveredRow = -1;
};

} // namespace glacier
