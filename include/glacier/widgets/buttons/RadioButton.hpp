#pragma once
#include "glacier/widgets/buttons/AbstractButton.hpp"

namespace glacier {
class RadioButton : public AbstractButton {
public:
  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "RadioButton";
  }

  explicit RadioButton(std::string text = {}, Widget* parent = nullptr)
  : AbstractButton(std::move(text), parent, true) {}

  void setChecked(bool checked) override;
  [[nodiscard]] Size sizeHint() const override;

protected:
  void paintFocus(render::Renderer&, const Theme&) override;

  bool nextChecked() const override {
    return true;
  }

  void paint(render::Renderer&, const Theme&) override;

private:
  Transition<float> m_dot;
};
} // namespace glacier
