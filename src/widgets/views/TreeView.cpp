#include "glacier/widgets/views/TreeView.hpp"
#include "../core/ControlArrows.hpp"
#include "../core/Indicators.hpp"
#include "glacier/core/Keyboard.hpp"
#include "glacier/util/Utilities.hpp"

#include <cmath>

namespace glacier {
namespace {
template <typename Nodes>
auto* visibleNode(Nodes& nodes, int& row, int* depth = nullptr, int* parent = nullptr, int level = 0, int target = 0, int ancestor = -1) noexcept {
  using Node = decltype(nodes.data());
  for (auto& node : nodes) {
    if (row-- == 0) {
      if (depth) {
        *depth = level;
      }

      if (parent) {
        *parent = ancestor;
      }

      return &node;
    }

    if (node.expanded && !node.children.empty()) {
      Node child = visibleNode(node.children, row, depth, parent, level + 1, target, target - row - 1);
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

TreeNode& TreeView::addRootItem(std::string label, Image icon) {
  m_roots.push_back(TreeNode{std::move(label), true, {}, {}, {}, std::move(icon)});
  return m_roots.back();
}

void TreeView::setBranchRadius(float radius) noexcept {
  m_branchRadius = std::isfinite(radius) ? util::clamp(radius, 0.f, skRowHeight * .5f) : 0.f;
}

void TreeView::clear() {
  cancelDrag();
  m_roots.clear();
  m_firstRow = 0;
  clearHover();
  setSelectedRow(-1);
}

int TreeView::rowCount() const noexcept {
  const auto count = [](auto&& self, const std::vector<TreeNode>& nodes) -> int {
    int result = int(nodes.size());
    for (const auto& node : nodes) {
      if (node.expanded) {
        result += self(self, node.children);
      }
    }

    return result;
  };

  return count(count, m_roots);
}

int TreeView::visibleRowCount() const noexcept {
  return util::max(1, int((geometry().height - headerHeight()) / skRowHeight));
}

int TreeView::firstVisibleRow() const noexcept {
  return m_firstRow <= 0 ? 0 : util::min(m_firstRow, util::max(0, rowCount() - visibleRowCount()));
}

Rect TreeView::rowRect(int row) const noexcept {
  const auto& g = geometry();
  return {g.x + 2, g.y + headerHeight() + (row - firstVisibleRow()) * skRowHeight, util::max(0.f, g.width - 4), skRowHeight};
}

void TreeView::scrollToRow(int row) {
  if (row < 0 || row >= rowCount()) {
    return;
  }

  m_firstRow = util::clamp(firstVisibleRow(), row - visibleRowCount() + 1, row);
  m_hoveredRow = -1;
}

void TreeView::centerRow(int row) {
  const int count = rowCount();
  if (row < 0 || row >= count) {
    return;
  }

  m_firstRow = util::clamp(row - visibleRowCount() / 2, 0, util::max(0, count - visibleRowCount()));
  m_hoveredRow = -1;
}

bool TreeView::handleScrollBarEvent(const render::InputEvent& event) {
  if (!isEnabled() || !isVisible()) {
    m_scroll = {};
    m_columns.cancel();
    return false;
  }

  const auto g = geometry();
  if (m_columns.handle({g.x + 2, g.y, g.width - 4, g.height}, m_headers.empty() ? 0.f : headerHeight(), columnCount(), event)) {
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

bool TreeView::handleWheel(float delta, Vec2 position) {
  if (!isVisible() || !isEnabled() || !geometry().contains(position) || !std::isfinite(delta) || delta == 0) {
    return false;
  }

  const int first = firstVisibleRow();
  m_firstRow = util::clamp(first + (delta < 0 ? 3 : -3), 0, util::max(0, rowCount() - visibleRowCount()));
  handleMouseMove(position);
  return first != m_firstRow;
}

std::string_view TreeView::cellText(int row, int column) const noexcept {
  if (row < 0 || column < 0 || column >= columnCount()) {
    return {};
  }

  const auto* node = visibleNode(m_roots, row);
  if (!node) {
    return {};
  }

  if (!column) {
    return node->label;
  }

  if (column > int(node->columns.size())) {
    return {};
  }

  return node->columns[column - 1];
}

void TreeView::setExpanded(int row, bool expanded) {
  int index = row;
  auto* node = visibleNode(m_roots, index);
  if (!node || node->children.empty() || node->expanded == expanded) {
    return;
  }

  node->expanded = expanded;
  setSelectedRow(row);
  m_firstRow = firstVisibleRow();
  expansionChanged.emit(row, expanded);
}

bool TreeView::handleEvent(const render::InputEvent& event) {
  if (m_drag.source >= 0 && handleDrag(event)) {
    return true;
  }

  if (handleScrollBarEvent(event)) {
    return true;
  }

  using enum render::InputEventType;
  if (!isEnabled() || !isVisible()) {
    return false;
  }

  if (event.type == MouseMove) {
    m_pointer = {event.x, event.y};
    return handleMouseMove(m_pointer);
  }

  if (event.type == MouseWheel) {
    return handleWheel(event.y, m_pointer);
  }

  if (event.type == MouseDown && event.button == 1) {
    m_pointer = {event.x, event.y};
    const int row = rowAt(m_pointer);
    if (row < 0) {
      return false;
    }

    setFocused(true);
    int index = row;
    int depth = 0;
    const auto* node = visibleNode(m_roots, index, &depth);
    const float axis = geometry().x + 13 + 16 * depth;
    const bool arrow = std::abs(m_pointer.x - axis) <= 8;
    if (node && !node->children.empty() && m_pointer.x < geometry().x + 2 + columnWidth(0) && ((arrow && event.clicks < 2) || (!arrow && event.clicks == 2))) {
      setExpanded(row, !node->expanded);
    } else if (m_dragEnabled && node && node->draggable && event.clicks == 1 && (!arrow || node->children.empty())) {
      m_drag = {.source = row, .start = m_pointer};
    } else {
      setSelectedRow(row);
    }

    return true;
  }

  if (!isFocused()) {
    return false;
  }

  if (event.type == FocusLost) {
    setFocused(false);
    return false;
  }

  const int row = selectedRow();
  const bool pageUp = event.type == KeyInput && event.matches(Key::PageUp);
  const bool pageDown = event.type == KeyInput && event.matches(Key::PageDown);
  if (pageUp || pageDown || event.type == KeyUp || event.type == KeyDown || event.type == KeyHome || event.type == KeyEnd) {
    const int last = rowCount() - 1;
    if (last < 0) {
      return false;
    }

    if (event.type == KeyEnd) {
      setSelectedRow(last);
    } else if (event.type == KeyHome || row < 0) {
      setSelectedRow(0);
    } else {
      int distance = pageUp || pageDown ? visibleRowCount() : 1;
      if (pageUp && geometry().height - headerHeight() > static_cast<float>(distance) * skRowHeight) {
        ++distance;
      }

      const bool up = pageUp || event.type == KeyUp;
      setSelectedRow(util::clamp(row + (up ? -distance : distance), 0, last));
    }

    return true;
  }

  if (row < 0) {
    return false;
  }

  int index = row;
  int parent = -1;
  const auto* node = visibleNode(m_roots, index, nullptr, &parent, 0, row);
  if (!node) {
    return false;
  }

  if (event.type == KeyLeft) {
    if (node->expanded && !node->children.empty()) {
      setExpanded(row, false);
    } else if (parent >= 0) {
      setSelectedRow(parent);
    }

    return true;
  }

  if (node->children.empty()) {
    return false;
  }

  if (event.type == KeyRight) {
    if (node->expanded) {
      setSelectedRow(row + 1);
    } else {
      setExpanded(row, true);
    }

    return true;
  }

  if (event.type == KeyEnter || event.type == KeySpace) {
    setExpanded(row, !node->expanded);
    return true;
  }

  return false;
}

void TreeView::setSelectedRow(int row) {
  if (m_selectedRow != row) {
    scrollToRow(row);
    m_selectedRow = row;
    selectionChanged.emit(m_selectedRow);
  }
}

int TreeView::rowAt(const Vec2& pos) const noexcept {
  if (scrollTrack().bounds.contains(pos)) {
    return -1;
  }

  if (!isVisible() || !isEnabled() || !util::rectContainsPoint(geometry(), pos)) {
    return -1;
  }

  const float localY = pos.y - (geometry().y + headerHeight());
  if (localY < 0.0f) {
    return -1;
  }

  const int targetRow = firstVisibleRow() + static_cast<int>(util::floor(localY / skRowHeight));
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
  if (!handleEvent({.type = render::InputEventType::MouseDown, .x = pos.x, .y = pos.y, .button = 1})) {
    return false;
  }

  handleEvent({.type = render::InputEventType::MouseUp, .x = pos.x, .y = pos.y, .button = 1});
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

Size TreeView::sizeHint() const {
  return {200.0f, 180.0f};
}

void TreeView::paint(render::Renderer& renderer, const Theme& theme) {
  const Rect& g = geometry();
  const auto style =
      styled(theme, "TreeView", {theme.palette.viewText.value_or(theme.palette.textPrimary), theme.palette.base, theme.palette.border, theme.metrics.borderWidth, theme.metrics.cornerRadius});
  renderer.drawRect(g, style.background, style.border, style.radius, style.borderWidth);
  renderer.pushClipRect(util::rectInset(g, Margins::uniform(style.borderWidth)));

  const auto clip = renderer.currentClipRect();
  if (clip.width <= 0 || clip.height <= 0) {
    renderer.popClipRect();
    return;
  }

  m_columns.fit([&](int column) {
    float width = renderer.measureText(m_headers[column]).width;
    const auto walk = [&](auto&& self, const auto& nodes, int depth) -> void {
      for (const auto& node : nodes) {
        if (!column) {
          width = util::max(width, renderer.measureText(node.label).width + 22 + depth * 16 + (!node.icon.isNull() ? skRowHeight : 0.f));
        } else if (column <= int(node.columns.size())) {
          width = util::max(width, renderer.measureText(node.columns[column - 1]).width);
        }

        if (node.expanded) {
          self(self, node.children, depth + 1);
        }
      }
    };

    walk(walk, m_roots, 0);
    return width + 14;
  });

  const auto aligned = [&](int column, float x, float right, float width) {
    const float extra = util::max(0.f, right - x - width - 6);
    const auto alignment = columnAlignment(column);
    return x + (alignment == Alignment::Trailing ? extra : alignment == Alignment::Center ? extra * .5f : 0.f);
  };

  const auto drawCell = [&](int column, Rect rect, std::string_view text, Color color) {
    const auto cell = rect;
    if (cell.width <= 0 || !util::rectOverlaps(cell, clip)) {
      return;
    }

    renderer.pushClipRect(cell);
    const auto size = renderer.measureText(text);
    renderer.drawText({aligned(column, rect.x + 6, rect.right(), size.width), util::centerTextInRect(rect, size).y}, text, color);
    renderer.popClipRect();
  };

  if (!m_headers.empty()) {
    float x = g.x + 2;
    for (int col = 0; col < columnCount(); ++col) {
      const float width = columnWidth(col);
      drawCell(col, {x, g.y, width, headerHeight()}, m_headers[col], style.foreground);
      x += width;
    }

    renderer.drawRectFilled({g.x, g.y + headerHeight() - renderer.pixelSize(), g.width, renderer.pixelSize()}, style.border);
  }

  if (isDragging()) {
    updateDropTarget();
  }

  const int first = firstVisibleRow();
  float cursorY = g.y + headerHeight();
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
      if (cursorY >= clip.bottom()) {
        return;
      }

      const bool more = &node != &nodes.back();
      if (row < first || cursorY + skRowHeight <= clip.y) {
        if (row >= first) {
          cursorY += skRowHeight;
        }

        ++row;
        if (node.expanded && !node.children.empty()) {
          continues.push_back(more);
          self(self, node.children);
          continues.pop_back();
        }

        continue;
      }

      const Rect bounds{g.x + 2.f, cursorY, util::max(0.f, g.width - 4.f), skRowHeight};
      if (row == m_selectedRow) {
        detail::rowHighlight(renderer, bounds, theme, true);
      } else if (row == m_hoveredRow) {
        detail::rowHighlight(renderer, bounds, theme, false);
      }

      const float width = columnWidth(0);
      renderer.pushClipRect({bounds.x, bounds.y, width, skRowHeight});
      if (m_lines != BranchLines::None && !continues.empty()) {
        for (size_t i = 1; i < continues.size(); ++i) {
          if (continues[i]) {
            guide(origin + static_cast<float>(i - 1) * indent, cursorY, skRowHeight, true);
          }
        }

        const float x = axis - indent;
        const float y = cursorY + skRowHeight * .5f;
        const float r = m_branchRadius;
        guide(x, cursorY, more ? skRowHeight : skRowHeight * .5f - r, true);
        if (r > 0.f) {
          const float cx = x + pixel * .5f;
          const float cy = y + pixel * .5f;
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
        detail::drawArrow(renderer, {axis - 8.f, cursorY, 16.f, skRowHeight}, node.expanded ? detail::Arrow::Down : detail::Arrow::Right, theme.palette.textPrimary);
        if (node.expanded && m_lines != BranchLines::None) {
          guide(axis, cursorY + 15.f, skRowHeight - 15.f, true);
        }
      }

      const auto fg = theme.palette.systemColors && row == m_selectedRow                 ? theme.palette.accentText
                      : continues.empty() || row == m_selectedRow || row == m_hoveredRow ? style.foreground
                                                                                         : theme.palette.textSecondary;
      float labelX = axis + 11.f;
      if (!node.icon.isNull()) {
        constexpr float side = skRowHeight - 4.f;
        const auto size = node.icon.fittedSize({side, side});
        renderer.drawImage({labelX + (side - size.width) * .5f, cursorY + (skRowHeight - size.height) * .5f, size.width, size.height}, node.icon, isEnabled() ? 1.f : .4f);
        labelX += side + 4.f;
      }

      const auto labelSize = renderer.measureText(node.label);
      const auto labelColor = theme.palette.systemColors && row == m_selectedRow ? fg : node.labelColor.value_or(fg);
      renderer.drawText({aligned(0, labelX, bounds.x + width, labelSize.width), util::centerTextInRect(bounds, labelSize).y}, node.label, labelColor);
      renderer.popClipRect();
      float cellX = bounds.x + width;
      for (int col = 1; col < columnCount(); ++col) {
        const float cellWidth = columnWidth(col);
        const auto index = size_t(col - 1);
        const auto color = index < node.columnColors.size() && !(theme.palette.systemColors && row == m_selectedRow) ? node.columnColors[index].value_or(fg) : fg;
        const auto text = index < node.columns.size() ? std::string_view(node.columns[index]) : std::string_view{};
        drawCell(col, {cellX, cursorY, cellWidth, skRowHeight}, text, color);
        cellX += cellWidth;
      }

      cursorY += skRowHeight;
      ++row;
      if (node.expanded && !node.children.empty()) {
        continues.push_back(more);
        self(self, node.children);
        continues.pop_back();
      }
    }
  };

  paintRows(paintRows, m_roots);
  float dividerX = g.x + 2;
  for (int column = 0; column + 1 < columnCount(); ++column) {
    dividerX += columnWidth(column);
    m_columns.paintDivider(renderer, theme, column, dividerX, g, style.border);
  }

  if (isDragging()) {
    paintDrag(renderer, theme);
  }

  m_scroll.paint(renderer, theme, scrollTrack(), firstVisibleRow());
  renderer.popClipRect();
}

} // namespace glacier
