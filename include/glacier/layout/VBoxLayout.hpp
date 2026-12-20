#pragma once

#include "glacier/layout/BoxLayout.hpp"

namespace glacier {

class VBoxLayout final : public BoxLayout {
public:
  explicit VBoxLayout(Widget* owner = nullptr)
  : BoxLayout(Orientation::Vertical, owner) {}
};

} // namespace glacier
