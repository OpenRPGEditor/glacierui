#pragma once

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace glacier {
// Rows on the two sides share an index, even across insertions and removals.
// A negative line number is a gap. A negative change is unchanged context.
class LineDiff {
public:
  enum class Side {
    Left,
    Right
  };

  struct Row {
    int left;
    int right;
    int change;
  };

  struct Change {
    int first;
    int count;
  };

  void compare(std::string_view left, std::string_view right);

  [[nodiscard]] const std::vector<Row>& rows() const {
    return m_rows;
  }

  [[nodiscard]] const std::vector<Change>& changes() const {
    return m_changes;
  }

  [[nodiscard]] std::string_view line(Side side, int index) const;
  // Unspecified choices default to Left. Preserve original line endings.
  [[nodiscard]] std::string merged(std::span<const Side> choices) const;

private:
  void align(int left, int endLeft, int right, int endRight, int depth);
  void changed(int left, int endLeft, int right, int endRight);
  std::vector<std::string> m_left;
  std::vector<std::string> m_right;
  std::vector<Row> m_rows;
  std::vector<Change> m_changes;
};
} // namespace glacier
