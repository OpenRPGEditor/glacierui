#ifdef NDEBUG
#undef NDEBUG
#endif

#include "glacier/core/LineDiff.hpp"
#include "glacier/widgets/views/DiffView.hpp"
#include <array>
#include <cassert>
#include <random>
#include <string>
#include <vector>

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

  {
    using Section = glacier::LineDiff::Section;
    using enum glacier::render::InputEventType;
    const std::array sections{Section{.title = "Missing", .left = {}, .right = {}, .gap = 7}, Section{.title = {}, .left = "a\n", .right = {}, .continuation = true},
                              Section{.title = {}, .left = {}, .right = "a\n", .continuation = true}};
    excerpts.setGeometry({0, 0, 440, 100});
    excerpts.setSections(sections);
    assert(excerpts.difference().rows().size() == 3);
    assert(excerpts.difference().gap(0) == 7 && excerpts.difference().gap(1) == -1);
    assert(excerpts.changeCount() == 2);
    int requests = 0;
    bool direction = false;
    const auto connection = excerpts.gapRequested.connectScoped([&](int index, bool fromTop) {
      assert(index == 7);
      ++requests;
      direction = fromTop;
    });

    const auto button = excerpts.gapButtonRect(7);
    const auto click = [&](float release) {
      assert(excerpts.handleEvent({.type = MouseDown, .x = button.x + 5, .y = button.y + 5, .button = 1}));
      assert(excerpts.handleEvent({.type = MouseUp, .x = release, .y = button.y + 5, .button = 1}));
    };

    click(button.right() + 5);
    assert(requests == 0);
    click(button.x + 5);
    assert(requests == 1 && !direction);

    const std::array expanded{sections.front(), Section{.title = {}, .left = "1\n2\n3\n4\n5\n", .right = "1\n2\n3\n4\n5\n", .continuation = true}, sections.at(1), sections.at(2)};
    excerpts.setCurrentChange(1);
    excerpts.setSections(expanded, 7, false);
    assert(excerpts.currentChange() == 1);
    assert(excerpts.scrollOffset().y > 0);
    excerpts.setSections(sections);
    excerpts.setSections(expanded, 7, true);
    assert(excerpts.scrollOffset().y == 0);

    const std::array middle{sections.at(1), sections.front(), sections.at(2)};
    const std::array partial{sections.at(1), expanded.at(1), sections.front(), expanded.at(1), sections.at(2)};
    excerpts.setSections(middle);
    const auto original = excerpts.gapButtonRect(7);
    excerpts.setSections(partial, 7, true);
    assert(excerpts.gapButtonRect(7) == original);
  }

  glacier::LineDiff diff;
  {
    using Section = glacier::LineDiff::Section;
    std::string title = "Removed";
    const std::array sections{Section{.title = title, .left = "same\n", .right = {}}, Section{.title = "Added", .left = {}, .right = "same\n"}, Section{.title = "Empty", .left = {}, .right = {}}};
    diff.compareSections(sections);
    title.clear();
  }

  assert(diff.rows().size() == 5 && diff.changes().size() == 2);
  assert(diff.heading(0) == "Removed" && diff.heading(2) == "Added" && diff.heading(4) == "Empty");
  assert(diff.heading(-1).empty() && diff.heading(1).empty() && diff.heading(5).empty());
  for (const auto& row : diff.rows()) {
    if (row.change < 0) {
      assert(row.left == -1 && row.right == -1);
    }
  }

  assert(diff.changes().at(0).first == 1 && diff.changes().at(1).first == 3);
  assert(diff.merged({}) == "same\n");
  const std::array duplicate{Left, Right};
  assert(diff.merged(duplicate) == "same\nsame\n");
  diff.compare("one", "two");
  assert(diff.heading(0).empty() && diff.heading(4).empty());
  diff.compareSections({});
  assert(diff.rows().empty() && diff.changes().empty());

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
