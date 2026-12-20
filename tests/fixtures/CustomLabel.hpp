#pragma once

#include "glacier/widgets/display/Label.hpp"

namespace demo {

// glacier:widget demo::CustomLabel
class CustomLabel final : public glacier::Label {
public:
  using Label::Label;

  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "CustomLabel";
  }
};

} // namespace demo
