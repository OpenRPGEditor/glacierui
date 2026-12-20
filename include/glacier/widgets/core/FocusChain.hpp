#pragma once
#include "glacier/widgets/core/Widget.hpp"

namespace glacier {
// Resolves tab order from current child order, including dynamically added controls.
class FocusChain {
public:
  explicit FocusChain(Widget& root)
  : m_root(root) {}

  [[nodiscard]] std::vector<Widget*> tabStops() const;
  Widget* current() const;
  bool handleEvent(const render::InputEvent& event) { return dispatch(nullptr, event); }
  bool handleEvent(render::Renderer& renderer, const render::InputEvent& event) { return dispatch(&renderer, event); }

private:
  Widget& m_root;
  std::vector<Widget*> controls() const;
  void select(Widget* next);
  bool dispatch(render::Renderer* renderer, const render::InputEvent& event);
};
} // namespace glacier
