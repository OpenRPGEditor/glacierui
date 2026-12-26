#include "glacier/core/LineDiff.hpp"
#include "glacier/widgets/views/DiffView.hpp"
#include <cassert>
#include <random>

int main() {
  using enum glacier::LineDiff::Side;
  glacier::DiffView excerpts;
  excerpts.setTexts("file\nold\n", "file\nnew\nextra\n");
  excerpts.setLineNumbers({0, 102}, {0, 203, 204});
  assert(excerpts.lineNumber(Left, 0) == 0);
  assert(excerpts.lineNumber(Left, 1) == 102);
  assert(excerpts.lineNumber(Right, 1) == 203);
  assert(excerpts.lineNumber(Right, 2) == 204);
  excerpts.setTexts("one", "two");
  assert(excerpts.lineNumber(Left, 0) == 1);

  glacier::LineDiff diff;
  const auto verify = [&](const std::string& left, const std::string& right) {
    diff.compare(left, right);
    const std::vector rightSide(diff.changes().size(), Right);
    assert(diff.merged({}) == left);
    assert(diff.merged(rightSide) == right);
    int a{}, b{};
    for (const auto& row : diff.rows()) {
      assert(row.left >= 0 || row.right >= 0);
      if (row.left >= 0) {
        assert(row.left == a++);
      }

      if (row.right >= 0) {
        assert(row.right == b++);
      }

      if (row.change < 0) {
        assert(diff.line(Left, row.left) == diff.line(Right, row.right));
      } else {
        assert(row.change < int(diff.changes().size()));
        const auto& change = diff.changes()[row.change];
        assert(change.count > 0 && change.first >= 0 && change.first + change.count <= int(diff.rows().size()));
      }
    }
  };

  verify("", "");
  assert(diff.changes().empty());
  verify("only left\r\n", "");
  verify("", "only right");
  verify("first\noriginal\nmiddle\nremoved\nend", "first\nreplacement\nextra\nmiddle\nend");
  assert(diff.changes().size() == 2);
  const glacier::LineDiff::Side choices[]{Right, Left};
  assert(diff.merged(choices) == "first\nreplacement\nextra\nmiddle\nremoved\nend");
  verify("a\r\nb\n", "a\nb");
  verify(std::string("a\0b", 3), "a");
  std::string common;
  for (int i = 0; i < 16000; ++i) {
    common += std::to_string(i) + "\n";
  }

  verify("a\n" + common + "old", "b\n" + common + "new");
  assert(diff.changes().size() == 2);
  verify(std::string(5000, '\n'), "x\n" + std::string(6000, '\n') + "x");
  std::mt19937 engine(4021);
  for (int pass = 0; pass < 3000; ++pass) {
    const auto sample = [&] {
      std::string result;
      for (auto n = engine() % 40; n; --n) {
        result += std::to_string(engine() % 7) + (engine() % 5 ? "\n" : "\r\n");
      }

      return result;
    };

    verify(sample(), sample());
  }
}
