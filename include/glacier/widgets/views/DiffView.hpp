#pragma once

#include "glacier/core/LineDiff.hpp"
#include "glacier/widgets/containers/ScrollViewport.hpp"
#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace glacier {
// A synchronized, read-only comparison. The caller decides which changes
// to apply and owns the lifetime and storage of the source documents.
class DiffView : public Widget {
public:
  explicit DiffView(Widget* parent = nullptr);

  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "DiffView";
  }

  // Compare independent excerpts in one scrollable view. Each heading spans
  // both panes. This switches the view to read-only comparison mode.
  // Preserve the previously visible side of an expanding gap.
  void setSections(std::span<const LineDiff::Section> sections, int anchorGap = -1, bool fromTop = true);
  [[nodiscard]] Rect gapButtonRect(int gap) const;

  // Both legacy hit targets now address the same button.
  [[nodiscard]] Rect gapButtonRect(int gap, bool) const {
    return gapButtonRect(gap);
  }

  void setTexts(std::string_view left, std::string_view right);
  // Excerpts may skip lines or include headings. Zero leaves the gutter
  // blank. Calling setTexts restores consecutive one-based numbering.
  void setLineNumbers(std::vector<std::size_t> left, std::vector<std::size_t> right);
  [[nodiscard]] std::size_t lineNumber(LineDiff::Side side, std::size_t index) const;

  void setHeaders(std::string left, std::string right);
  bool setFont(FontDescriptor font);
  void setCurrentChange(int index);

  void nextChange() {
    move(1);
  }

  void previousChange() {
    move(-1);
  }

  [[nodiscard]] Rect navigationButtonRect(bool next) const;
  // With actions enabled, the center pane previews the selected lines.
  // Unresolved changes preview the original until the caller records a choice.
  // Styles DiffView, DiffHeader and DiffGutter control the surface. In
  // DiffConflict and DiffResolved, the background colors a line, border
  // colors its connecting band and foreground marks the active change.
  // DiffAction, DiffSelection, DiffKey, DiffString, DiffNumber, DiffLiteral
  // and DiffPunctuation can also be overridden with setStyleSheet().
  void setChangeActionsVisible(bool visible);

  [[nodiscard]] bool changeActionsVisible() const {
    return m_actions;
  }

  void setResolution(int change, std::optional<LineDiff::Side> side);
  [[nodiscard]] std::optional<LineDiff::Side> resolution(int change) const;
  [[nodiscard]] Rect changeActionRect(int change, LineDiff::Side side, bool accept) const;

  void setJsonHighlighting(bool enabled) {
    m_json = enabled;
  }

  [[nodiscard]] int currentChange() const {
    return m_current;
  }

  [[nodiscard]] int changeCount() const {
    return int(m_diff.changes().size());
  }

  [[nodiscard]] const LineDiff& difference() const {
    return m_diff;
  }

  [[nodiscard]] Size sizeHint() const override {
    return {720, 360};
  }

  [[nodiscard]] Vec2 scrollOffset() const {
    return m_viewport.offset();
  }

  void setGeometry(const Rect& bounds) override;
  bool handleEvent(const render::InputEvent& event);
  Signal<int> currentChanged;
  // The second argument anchors the top edge except for a leading gap.
  Signal<int, bool> gapRequested;
  Signal<int, LineDiff::Side> changeRequested;

protected:
  void paint(render::Renderer& renderer, const Theme& theme) override;

private:
  struct GapHit {
    int index;
    bool fromTop;
    bool operator==(const GapHit&) const = default;
  };

  [[nodiscard]] Rect gapControl(int row) const;
  [[nodiscard]] std::optional<GapHit> gapAt(Vec2 point) const;

  struct ActionHit {
    int change;
    LineDiff::Side side;
    bool accept;
    bool operator==(const ActionHit&) const = default;
  };

  [[nodiscard]] std::optional<ActionHit> actionAt(Vec2 point) const;
  void drawActions(render::Renderer& renderer, const Theme& theme, int change, LineDiff::Side side);
  // Prefix lengths let each pane elide its own missing rows. Coordinates
  // are projected from the shared scroll position without padding the text.
  void numberResult() const;
  [[nodiscard]] float laneOffset(int column) const;
  [[nodiscard]] int firstChangeAt(float y, int column) const;
  [[nodiscard]] int changeAt(Vec2 point) const;
  [[nodiscard]] float bridgeWidth() const;
  void paintMerge(render::Renderer& renderer, const Theme& theme, const FontDescriptor& font);
  static std::string displayLine(std::string_view line);
  void resetComparison(int current = 0);
  void arrange();
  void reveal();
  void move(int offset);
  LineDiff m_diff;
  std::array<std::vector<std::size_t>, 2> m_numbers;
  std::size_t m_largestNumber{};
  ScrollViewport m_viewport;
  std::array<std::string, 2> m_headers;
  std::optional<FontDescriptor> m_font;
  FontDescriptor m_previousFont;
  Vec2 m_pointer{};
  float m_lineHeight{21};
  float m_gutter{44};
  float m_contentWidth{};
  int m_current{-1};
  bool m_measure{true};
  bool m_reveal{};
  bool m_actions{};
  bool m_json{};
  mutable bool m_renumber{};
  int m_navigationPress{};
  std::optional<GapHit> m_gapPress;
  std::optional<ActionHit> m_press;
  std::vector<std::optional<LineDiff::Side>> m_choices;
  mutable std::vector<std::array<int, 3>> m_offsets;
};
} // namespace glacier
