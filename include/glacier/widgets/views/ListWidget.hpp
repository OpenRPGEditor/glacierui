#pragma once

#include "glacier/widgets/views/TableView.hpp"

namespace glacier {
class ListWidget final : public TableView {
public:
  explicit ListWidget(Widget* parent = nullptr)
  : TableView(parent) {
    setHeaders({""});
    setHeaderVisible(false);
  }

  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "ListWidget";
  }

  void addItem(std::string text) {
    addRow({std::move(text)});
  }

  void addItem(std::string text, Image icon) {
    addItem(std::move(text));
    setCellIcon(count() - 1, 0, std::move(icon));
  }

  void clear() {
    clearRows();
  }

  [[nodiscard]] int count() const noexcept {
    return rowCount();
  }

  [[nodiscard]] int currentRow() const noexcept {
    return selectedRow();
  }

  [[nodiscard]] std::string_view currentText() const noexcept {
    return cellText(currentRow(), 0);
  }

  void setCurrentRow(int row) {
    setSelectedRow(row);
  }

private:
  using TableView::addRow;
  using TableView::setHeaders;
};
} // namespace glacier
