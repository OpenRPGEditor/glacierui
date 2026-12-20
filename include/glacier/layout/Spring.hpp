#pragma once

#include "glacier/widgets/core/Widget.hpp"

namespace glacier {
// In a box the primary axis follows the layout. On a free canvas the long
// side of the placed rectangle selects the row or column to expand.
class Spring final : public Widget {
public:
  explicit Spring(Widget* parent = nullptr)
  : Widget(parent) {
    setSizePolicy(SizePolicy::Expanding, SizePolicy::Expanding);
  }

  void setGeometry(const Rect& bounds) override {
    m_horizontal = bounds.width >= bounds.height;
    Widget::setGeometry(bounds);
  }

  void setHorizontal(bool horizontal) noexcept {
    m_horizontal = horizontal;
  }

  [[nodiscard]] bool horizontal() const noexcept {
    return m_horizontal;
  }

  void setWeight(int weight) {
    m_weight = util::max(1, weight);
    updateGeometry();
  }

  [[nodiscard]] int weight() const noexcept {
    return m_weight;
  }

  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "Spring";
  }

private:
  bool m_horizontal{true};
  int m_weight{1};
};
} // namespace glacier
