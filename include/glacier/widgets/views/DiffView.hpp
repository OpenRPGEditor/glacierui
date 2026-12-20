#pragma once

#include "glacier/core/LineDiff.hpp"
#include "glacier/widgets/containers/ScrollViewport.hpp"
#include <array>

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
  [[nodiscard]] int currentChange() const { return m_current; }
  [[nodiscard]] int changeCount() const { return int(m_diff.changes().size()); }
  [[nodiscard]] const LineDiff& difference() const { return m_diff; }
  [[nodiscard]] Size sizeHint() const override { return {720, 360}; }
  [[nodiscard]] Vec2 scrollOffset() const { return m_viewport.offset(); }
  void setGeometry(const Rect& bounds) override;
  bool handleEvent(const render::InputEvent& event);
  Signal<int> currentChanged;

protected:
  void paint(render::Renderer& renderer, const Theme& theme) override;

private:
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
};
} // namespace glacier
