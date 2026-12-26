#ifndef GLACIER_ROW_SELECTION_HPP
#define GLACIER_ROW_SELECTION_HPP

#include <concepts>
#include <utility>
#include <vector>

namespace glacier {
template <class Model>
concept RowModel = requires(const Model& model, int row) {
  { model.rowCount() } -> std::convertible_to<int>;
  { model.selectionRow(row) } -> std::same_as<int>;
};

// Project consecutive model rows into selectable groups as the view is built.
// A filtered group starts at its first visible member.
class RowSelection {
public:
  void clear() {
    m_groups.clear();
  }

  void append(const RowModel auto& model, int row) {
    const int owner = row >= 0 && row < model.rowCount() ? model.selectionRow(row) : -1;
    const int index = static_cast<int>(m_groups.size());
    const int first = owner >= 0 && index > 0 && m_groups.back().owner == owner ? m_groups.back().first : index;
    m_groups.push_back({.owner = owner, .first = first, .last = index});
    m_groups.at(first).last = index;
  }

  [[nodiscard]] int resolve(int index) const {
    return contains(index) ? m_groups.at(index).first : index;
  }

  [[nodiscard]] int adjacent(int index, int direction) const {
    const int first = resolve(index);
    if (!contains(first)) {
      return index + direction;
    }

    return direction < 0 ? resolve(first - 1) : m_groups.at(first).last + 1;
  }

private:
  struct Group {
    int owner;
    int first;
    int last;
  };

  [[nodiscard]] bool contains(int index) const {
    return index >= 0 && std::cmp_less(index, m_groups.size());
  }

  std::vector<Group> m_groups;
};
} // namespace glacier
#endif
