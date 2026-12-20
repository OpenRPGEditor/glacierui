#pragma once

#include "glacier/widgets/buttons/AbstractButton.hpp"

#include <string>
#include <string_view>

namespace glacier {

class CheckBox : public AbstractButton {
public:
  [[nodiscard]] std::string_view styleType() const noexcept override { return "CheckBox"; }

  explicit CheckBox(std::string text = {}, Widget* parent = nullptr);

  [[nodiscard]] Size sizeHint() const override;

protected:
  void paintFocus(render::Renderer&, const Theme&) override;
  void paint(render::Renderer& renderer, const Theme& theme) override;

private:
  Transition<float> m_mark;
};

} // namespace glacier
