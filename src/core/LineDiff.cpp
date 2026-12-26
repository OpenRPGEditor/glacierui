#include "glacier/core/LineDiff.hpp"
#include "glacier/util/Utilities.hpp"

#include <unordered_map>

namespace glacier {
namespace {
void appendLines(std::string_view text, std::vector<std::string>& result) {
  while (!text.empty()) {
    const auto next = text.find('\n');
    const size_t count = next == std::string_view::npos ? text.size() : next + 1;
    result.emplace_back(text.substr(0, count));
    text.remove_prefix(count);
  }
}
} // namespace

void LineDiff::clear() {
  m_rows.clear();
  m_changes.clear();
  m_left.clear();
  m_right.clear();
  m_headings.clear();
}

void LineDiff::append(std::string_view left, std::string_view right) {
  const auto firstLeft = static_cast<int>(m_left.size());
  const auto firstRight = static_cast<int>(m_right.size());
  appendLines(left, m_left);
  appendLines(right, m_right);
  align(firstLeft, static_cast<int>(m_left.size()), firstRight, static_cast<int>(m_right.size()), 0);
}

void LineDiff::compare(std::string_view left, std::string_view right) {
  clear();
  append(left, right);
}

void LineDiff::compareSections(std::span<const Section> sections) {
  clear();
  for (const auto& section : sections) {
    if (!section.continuation) {
      m_headings.emplace(static_cast<int>(m_rows.size()), Heading{.title = std::string(section.title), .gap = section.gap});
      m_rows.push_back({.left = -1, .right = -1, .change = -1});
    }

    append(section.left, section.right);
  }
}

std::string_view LineDiff::heading(int row) const {
  const auto found = m_headings.find(row);
  if (found == m_headings.end()) {
    return {};
  }

  return found->second.title;
}

int LineDiff::gap(int row) const {
  const auto found = m_headings.find(row);
  return found == m_headings.end() ? -1 : found->second.gap;
}

int LineDiff::gapRow(int index) const {
  if (index >= 0) {
    for (const auto& [row, heading] : m_headings) {
      if (heading.gap == index) {
        return row;
      }
    }
  }

  return -1;
}

std::string_view LineDiff::line(Side side, int index) const {
  const auto& lines = side == Side::Left ? m_left : m_right;
  if (index < 0 || index >= int(lines.size())) {
    return {};
  }

  return lines[index];
}

std::string LineDiff::merged(std::span<const Side> choices) const {
  std::string result;
  for (const auto& row : m_rows) {
    const bool right = row.change >= 0 && size_t(row.change) < choices.size() && choices[row.change] == Side::Right;
    result += right ? line(Side::Right, row.right) : line(Side::Left, row.left);
  }

  return result;
}

void LineDiff::changed(int left, int endLeft, int right, int endRight) {
  if (left == endLeft && right == endRight) {
    return;
  }

  const int count = util::max(endLeft - left, endRight - right);
  const int index = int(m_changes.size());
  m_changes.push_back({int(m_rows.size()), count});
  for (int i = 0; i < count; ++i) {
    m_rows.push_back({left + i < endLeft ? left + i : -1, right + i < endRight ? right + i : -1, index});
  }
}

void LineDiff::align(int left, int endLeft, int right, int endRight, int depth) {
  while (left < endLeft && right < endRight && m_left[left] == m_right[right]) {
    m_rows.push_back({left++, right++, -1});
  }

  int tail = 0;
  while (left < endLeft && right < endRight && m_left[endLeft - 1] == m_right[endRight - 1]) {
    --endLeft;
    --endRight;
    ++tail;
  }

  const auto width = size_t(endRight - right) + 1;
  const auto height = size_t(endLeft - left) + 1;
  if (left == endLeft || right == endRight) {
    changed(left, endLeft, right, endRight);
  } else if (height <= 1'000'000 / width) {
    // Longest common subsequence on the remaining small range. Bound scratch
    // storage independently of the lengths of the files being compared.
    std::vector<int> common(width * height);
    const auto length = [&](int a, int b) -> int& {
      return common[size_t(a - left) * width + size_t(b - right)];
    };

    for (int a = endLeft - 1; a >= left; --a) {
      for (int b = endRight - 1; b >= right; --b) {
        length(a, b) = m_left[a] == m_right[b] ? 1 + length(a + 1, b + 1) : util::max(length(a + 1, b), length(a, b + 1));
      }
    }

    int firstLeft = left, firstRight = right;
    int a = left, b = right;
    while (a < endLeft && b < endRight) {
      if (m_left[a] == m_right[b]) {
        changed(firstLeft, a, firstRight, b);
        m_rows.push_back({a++, b++, -1});
        firstLeft = a;
        firstRight = b;
      } else if (length(a + 1, b) >= length(a, b + 1)) {
        ++a;
      } else {
        ++b;
      }
    }

    changed(firstLeft, endLeft, firstRight, endRight);
  } else {
    // Split large comparisons around an unambiguous shared line close to
    // the midpoint. Repetitive input without an anchor stays one change.
    int anchor = -1, match = -1;
    if (depth < 24) {
      std::unordered_map<std::string_view, int> positions;
      for (int b = right; b < endRight; ++b) {
        const auto [it, inserted] = positions.emplace(m_right[b], b);
        if (!inserted) {
          it->second = -1;
        }
      }

      const int middle = left + (endLeft - left) / 2;
      for (int a = left; a < endLeft; ++a) {
        const auto at = positions.find(m_left[a]);
        if (at != positions.end() && at->second >= 0 && (anchor < 0 || std::abs(middle - a) < std::abs(middle - anchor))) {
          anchor = a;
          match = at->second;
        }
      }
    }

    if (anchor < 0) {
      changed(left, endLeft, right, endRight);
    } else {
      align(left, anchor, right, match, depth + 1);
      m_rows.push_back({anchor, match, -1});
      align(anchor + 1, endLeft, match + 1, endRight, depth + 1);
    }
  }

  for (int i = 0; i < tail; ++i) {
    m_rows.push_back({endLeft + i, endRight + i, -1});
  }
}
} // namespace glacier
