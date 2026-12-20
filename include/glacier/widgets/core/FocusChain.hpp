#pragma once
#include "glacier/widgets/core/Widget.hpp"

namespace glacier {
// Resolves tab order from current child order, including dynamically added controls.
class FocusChain {
public:
  explicit FocusChain(Widget& root)
  : m_root(root) {}

  Widget* current() const;
  bool handleEvent(render::Renderer& renderer, const render::InputEvent& event);

private:
  Widget& m_root;
  std::vector<Widget*> controls() const;
  void select(Widget* next);
};
} // namespace glacier
