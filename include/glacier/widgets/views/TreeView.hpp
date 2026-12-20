#pragma once

#include "glacier/widgets/core/Widget.hpp"

#include <string>
#include <vector>

namespace glacier {

struct TreeNode {
  std::string label;
  bool expanded = true;
  std::vector<TreeNode> children;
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

  TreeNode& addRootItem(std::string label);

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
  float m_branchRadius = 0.f;
  BranchLines m_lines = BranchLines::None;
  std::vector<TreeNode> m_roots;
  int m_selectedRow = -1;
  int m_hoveredRow = -1;
};

} // namespace glacier
