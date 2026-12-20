#include "glacier/widgets/views/TreeView.hpp"
#include "../core/ControlArrows.hpp"
#include "../core/Indicators.hpp"
#include "glacier/util/Utilities.hpp"

#include <cmath>

namespace glacier {
namespace {
template <typename Nodes>
auto* visibleNode(Nodes& nodes, int& row) noexcept {
  using Node = decltype(nodes.data());
  for (auto& node : nodes) {
    if (row-- == 0) {
      return &node;
    }
    if (node.expanded && !node.children.empty()) {
      Node child = visibleNode(node.children, row);
      if (child) {
        return child;
      }
    }
  }
  return Node{};
}
} // namespace

TreeView::TreeView(Widget* parent)
: Widget(parent, "TreeView") {}

TreeNode& TreeView::addRootItem(std::string label) {
  m_roots.push_back(TreeNode{std::move(label), true, {}});
  return m_roots.back();
}

void TreeView::setBranchRadius(float radius) noexcept { m_branchRadius = std::isfinite(radius) ? util::clamp(radius, 0.f, kRowHeight * .5f) : 0.f; }

void TreeView::setSelectedRow(int row) {
  if (m_selectedRow != row) {
    m_selectedRow = row;
    selectionChanged.emit(m_selectedRow);
  }
}

int TreeView::rowAt(const Vec2& pos) const noexcept {
  if (!isVisible() || !isEnabled() || !util::rectContainsPoint(geometry(), pos)) {
    return -1;
  }
  const float localY = pos.y - (geometry().y + 4.0f);
  if (localY < 0.0f) {
    return -1;
  }
  const int targetRow = static_cast<int>(util::floor(localY / kRowHeight));
  int index = targetRow;
  return visibleNode(m_roots, index) ? targetRow : -1;
}

bool TreeView::handleMouseMove(const Vec2& pos) {
  if (!isVisible() || !isEnabled()) {
    m_hoveredRow = -1;
    setHovered(false);
    return false;
  }
  const bool inside = util::rectContainsPoint(geometry(), pos);
  setHovered(inside);
  m_hoveredRow = inside ? rowAt(pos) : -1;
  return inside;
}

bool TreeView::handleClick(const Vec2& pos) {
  const int targetRow = rowAt(pos);
  if (targetRow < 0) {
    return false;
  }
  int index = targetRow;
  auto* node = visibleNode(m_roots, index);
  if (!node) {
    return false;
  }
  if (!node->children.empty()) {
    node->expanded = !node->expanded;
  }
  setSelectedRow(targetRow);
  return true;
}

std::string_view TreeView::rowLabel(int targetRow) const noexcept {
  if (targetRow >= 0) {
    if (const auto* node = visibleNode(m_roots, targetRow)) {
      return node->label;
    }
  }
  return {};
}

Size TreeView::sizeHint() const { return {200.0f, 180.0f}; }

void TreeView::paint(render::Renderer& renderer, const Theme& theme) {
  const Rect& g = geometry();
  const auto style =
      styled(theme, "TreeView", {theme.palette.viewText.value_or(theme.palette.textPrimary), theme.palette.base, theme.palette.border, theme.metrics.borderWidth, theme.metrics.cornerRadius});
  renderer.drawRect(g, style.background, style.border, style.radius, style.borderWidth);
  renderer.pushClipRect(util::rectInset(g, Margins::uniform(style.borderWidth)));

  float cursorY = g.y + 4.0f;
  int row = 0;
  const float pixel = renderer.pixelSize();
  const auto guide = [&](float x, float y, float length, bool vertical) {
    const float step = m_lines == BranchLines::Dotted ? 3.f : length;
    for (float offset = 0; offset < length; offset += step) {
      const float span = m_lines == BranchLines::Dotted ? util::min(1.5f, length - offset) : length;
      const Rect line = vertical ? Rect{x, y + offset, pixel, span} : Rect{x + offset, y, span, pixel};
      renderer.drawRectFilled(line, theme.palette.border);
    }
  };
  std::vector<bool> continues;
  const auto paintRows = [&](auto&& self, const std::vector<TreeNode>& nodes) -> void {
    const float origin = g.x + 13.f;
    const float indent = 16.f;
    const float axis = origin + static_cast<float>(continues.size()) * indent;
    for (const auto& node : nodes) {
      if (cursorY >= g.bottom()) {
        return;
      }
      const Rect bounds{g.x + 2.f, cursorY, util::max(0.f, g.width - 4.f), kRowHeight};
      if (row == m_selectedRow) {
        detail::rowHighlight(renderer, bounds, theme, true);
      } else if (row == m_hoveredRow) {
        detail::rowHighlight(renderer, bounds, theme, false);
      }
      const bool more = &node != &nodes.back();
      if (m_lines != BranchLines::None && !continues.empty()) {
        for (size_t i = 1; i < continues.size(); ++i) {
          if (continues[i]) {
            guide(origin + static_cast<float>(i - 1) * indent, cursorY, kRowHeight, true);
          }
        }
        const float x = axis - indent;
        const float y = cursorY + kRowHeight * .5f;
        const float r = m_branchRadius;
        guide(x, cursorY, more ? kRowHeight : kRowHeight * .5f - r, true);
        if (r > 0.f) {
          const float cx = x + pixel * .5f, cy = y + pixel * .5f;
          if (m_lines == BranchLines::Dotted) {
            for (float distance = 1.5f; distance < r * 1.57079633f; distance += 3.f) {
              const float angle = distance / r;
              renderer.drawRectFilled({x + r * (1.f - std::cos(angle)), y - r * (1.f - std::sin(angle)), pixel, pixel}, theme.palette.border);
            }
          } else {
            constexpr float tangent = .55228475f;
            renderer.drawBezier({cx, cy - r}, {cx, cy - r * (1.f - tangent)}, {cx + r * (1.f - tangent), cy}, {cx + r, cy}, theme.palette.border, pixel);
          }
        }
        guide(x + r, y, (node.children.empty() ? indent + 5.f : indent - 6.f) - r, false);
      }
      if (!node.children.empty()) {
        detail::drawArrow(renderer, {axis - 8.f, cursorY, 16.f, kRowHeight}, node.expanded ? detail::Arrow::Down : detail::Arrow::Right, theme.palette.textPrimary);
        if (node.expanded && m_lines != BranchLines::None) {
          guide(axis, cursorY + 15.f, kRowHeight - 15.f, true);
        }
      }
      const auto fg = theme.palette.systemColors && row == m_selectedRow                 ? theme.palette.accentText
                      : continues.empty() || row == m_selectedRow || row == m_hoveredRow ? style.foreground
                                                                                         : theme.palette.textSecondary;
      renderer.drawText({axis + 11.f, util::centerTextInRect(bounds, renderer.measureText(node.label)).y}, node.label, fg);
      cursorY += kRowHeight;
      ++row;
      if (node.expanded && !node.children.empty()) {
        continues.push_back(more);
        self(self, node.children);
        continues.pop_back();
      }
    }
  };
  paintRows(paintRows, m_roots);
  renderer.popClipRect();
}

} // namespace glacier
