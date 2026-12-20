#pragma once

#include "glacier/core/LineDiff.hpp"
#include "glacier/widgets/containers/ScrollViewport.hpp"
#include <array>
#include <optional>

namespace glacier {
// A synchronized, read-only comparison. The caller decides which changes
// to apply and owns the lifetime and storage of the source documents.
class DiffView : public Widget {
public:
  explicit DiffView(Widget* parent = nullptr);
  [[nodiscard]] std::string_view styleType() const noexcept override { return "DiffView"; }
  void setTexts(std::string_view left, std::string_view right);
  void setHeaders(std::string left, std::string right);
  void setFont(FontDescriptor font);
  void setCurrentChange(int index);
  // With actions enabled, the center pane previews the selected lines.
  // Unresolved changes preview the original until the caller records a choice.
  void setChangeActionsVisible(bool visible);
  [[nodiscard]] bool changeActionsVisible() const { return m_actions; }
  void setResolution(int change, std::optional<LineDiff::Side> side);
  [[nodiscard]] std::optional<LineDiff::Side> resolution(int change) const;
  [[nodiscard]] Rect changeActionRect(int change, LineDiff::Side side, bool accept) const;
  void setJsonHighlighting(bool enabled) { m_json = enabled; }
  [[nodiscard]] int currentChange() const { return m_current; }
  [[nodiscard]] int changeCount() const { return int(m_diff.changes().size()); }
  [[nodiscard]] const LineDiff& difference() const { return m_diff; }
  [[nodiscard]] Size sizeHint() const override { return {720, 360}; }
  [[nodiscard]] Vec2 scrollOffset() const { return m_viewport.offset(); }
  void setGeometry(const Rect& bounds) override;
  bool handleEvent(const render::InputEvent& event);
  Signal<int> currentChanged;
  Signal<int, LineDiff::Side> changeRequested;

protected:
  void paint(render::Renderer& renderer, const Theme& theme) override;

private:
  struct ActionHit {
    int change;
    LineDiff::Side side;
    bool accept;
    bool operator==(const ActionHit&) const = default;
  };
  [[nodiscard]] std::optional<ActionHit> actionAt(Vec2 point) const;
  void drawActions(render::Renderer& renderer, const Theme& theme, int change, LineDiff::Side side);
  void numberResult();
  void arrange();
  void reveal();
  void move(int offset);
  LineDiff m_diff;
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
  bool m_renumber{};
  std::optional<ActionHit> m_press;
  std::vector<std::optional<LineDiff::Side>> m_choices;
  std::vector<int> m_result;
};
} // namespace glacier
