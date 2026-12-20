#pragma once

#include "glacier/widgets/core/Widget.hpp"

#include <string>
#include <vector>

namespace glacier {

class TableView : public Widget {
public:
  [[nodiscard]] std::string_view styleType() const noexcept override { return "TableView"; }

  explicit TableView(Widget* parent = nullptr);

  void setHeaderVisible(bool visible) noexcept { m_headerVisible = visible; }
  [[nodiscard]] bool isHeaderVisible() const noexcept { return m_headerVisible; }
  void setHeaders(std::vector<std::string> headers) { m_headers = std::move(headers); }

  void addRow(std::vector<std::string> row) { m_rows.push_back(std::move(row)); }

  void clearRows() {
    m_firstRow = 0;
    m_rows.clear();
    m_hoveredRow = -1;
    setSelectedRow(-1);
  }

  [[nodiscard]] int rowCount() const noexcept { return static_cast<int>(m_rows.size()); }

  [[nodiscard]] int columnCount() const noexcept { return static_cast<int>(m_headers.size()); }

  [[nodiscard]] int selectedRow() const noexcept { return m_selectedRow; }

  [[nodiscard]] int hoveredRow() const noexcept { return m_hoveredRow; }

  [[nodiscard]] int visibleRowCount() const noexcept;
  [[nodiscard]] int firstVisibleRow() const noexcept;
  void scrollToRow(int row);
  bool handleWheel(float delta, Vec2 position);
  void setSelectedRow(int row);
  void setHoveredRow(int row) noexcept;

  void clearHover() noexcept {
    m_hoveredRow = -1;
    setHovered(false);
  }

  [[nodiscard]] int rowAt(const Vec2& p) const noexcept;
  bool handleClick(const Vec2& p);
  bool handleMouseMove(const Vec2& p);

  [[nodiscard]] std::string_view cellText(int row, int col) const noexcept;
  [[nodiscard]] Size sizeHint() const override;
  Signal<int> rowSelected;

protected:
  void paint(render::Renderer& renderer, const Theme& theme) override;

private:
  bool m_headerVisible = true;
  [[nodiscard]] float headerHeight() const noexcept { return m_headerVisible ? 24.f : 0.f; }
  static constexpr float kRowHeight = 22.0f;

  std::vector<std::string> m_headers;
  std::vector<std::vector<std::string>> m_rows;
  int m_firstRow = 0;
  int m_selectedRow = -1;
  int m_hoveredRow = -1;
};

} // namespace glacier
