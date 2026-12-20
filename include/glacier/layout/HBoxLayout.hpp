#pragma once

#include "glacier/layout/BoxLayout.hpp"

namespace glacier {

class HBoxLayout final : public BoxLayout {
public:
  explicit HBoxLayout(Widget* owner = nullptr)
  : BoxLayout(Orientation::Horizontal, owner) {}
};

} // namespace glacier
