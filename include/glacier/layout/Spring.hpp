#pragma once

#include "glacier/widgets/core/Widget.hpp"

namespace glacier {
// Expands along the containing box's primary axis. The layout owns its weight.
class Spring final : public Widget {
public:
  explicit Spring(Widget* parent = nullptr)
  : Widget(parent) {
    setSizePolicy(SizePolicy::Expanding, SizePolicy::Expanding);
  }

  [[nodiscard]] std::string_view styleType() const noexcept override { return "Spring"; }
};
} // namespace glacier
