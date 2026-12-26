#include "glacier/widgets/views/RowSelection.hpp"

#include <array>
#include <cstdlib>

namespace {
class GroupedRows {
public:
  [[nodiscard]] static constexpr int rowCount() {
    return 7;
  }

  [[nodiscard]] static constexpr int selectionRow(int row) {
    constexpr std::array owners{0, 0, 0, 3, 4, 4, 6};
    return owners.at(row);
  }
};
} // namespace

int main() {
  const GroupedRows model;
  glacier::RowSelection selection;
  for (int row = 0; row < GroupedRows::rowCount(); ++row) {
    selection.append(model, row);
  }

  if (selection.resolve(2) != 0 || selection.adjacent(1, 1) != 3 || selection.adjacent(3, -1) != 0 || selection.adjacent(6, -1) != 4) {
    return EXIT_FAILURE;
  }

  if (selection.adjacent(0, -1) != -1 || selection.adjacent(6, 1) != GroupedRows::rowCount()) {
    return EXIT_FAILURE;
  }

  selection.clear();
  for (const int row : {1, 2, 4, 6}) {
    selection.append(model, row);
  }

  if (selection.resolve(1) != 0 || selection.adjacent(0, 1) != 2 || selection.adjacent(3, -1) != 2) {
    return EXIT_FAILURE;
  }

  selection.clear();
  selection.append(model, -1);
  selection.append(model, GroupedRows::rowCount());
  if (selection.resolve(1) != 1 || selection.resolve(-1) != -1) {
    return EXIT_FAILURE;
  }

  return EXIT_SUCCESS;
}
