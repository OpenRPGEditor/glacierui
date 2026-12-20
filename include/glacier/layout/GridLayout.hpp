#pragma once

#include "glacier/layout/Layout.hpp"

#include <vector>

namespace glacier {

class GridLayout final : public Layout {
public:
  struct Cell {
    Widget* widget = nullptr;
    int row = 0;
    int column = 0;
    int rowSpan = 1;
    int columnSpan = 1;
    Alignment hAlign = Alignment::Stretch;
    Alignment vAlign = Alignment::Stretch;
  };

  explicit GridLayout(Widget* owner = nullptr)
  : Layout(owner) {}

  void addWidget(Widget* widget) override;
  void addWidget(Widget* widget, int row, int column, int rowSpan = 1, int columnSpan = 1);

  void setRowStretch(int row, int stretch);
  void setColumnStretch(int column, int stretch);

  [[nodiscard]] Size sizeHint() const override;
  [[nodiscard]] Size minimumSize() const override;
  [[nodiscard]] Size maximumSize() const override;
  [[nodiscard]] std::uint8_t expandingDirections() const noexcept override;
  void setGeometry(const Rect& bounds) override;

  [[nodiscard]] const std::vector<Cell>& cells() const noexcept {
    return m_cells;
  }

private:
  int m_autoColumn = 0;
  std::vector<Cell> m_cells;
  std::vector<int> m_rowStretch;
  std::vector<int> m_colStretch;
};

} // namespace glacier
