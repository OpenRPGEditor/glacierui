#pragma once

#include "glacier/widgets/buttons/AbstractButton.hpp"

#include <string>
#include <string_view>

namespace glacier {

enum class CheckState {
  Unchecked,
  PartiallyChecked,
  Checked
};

class CheckBox : public AbstractButton {
public:
  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "CheckBox";
  }

  explicit CheckBox(std::string text = {}, Widget* parent = nullptr);

  void setIndicatorScale(float scale);

  [[nodiscard]] float indicatorScale() const noexcept {
    return m_indicatorScale;
  }

  [[nodiscard]] Rect indicatorRect() const noexcept;
  void setTristate(bool enabled = true);

  [[nodiscard]] bool isTristate() const noexcept {
    return m_tristate;
  }

  // Partial and full checks both report true through the binary button API.
  [[nodiscard]] CheckState checkState() const noexcept;
  void setCheckState(CheckState state);
  void setChecked(bool checked) override;
  Signal<CheckState> checkStateChanged;

  [[nodiscard]] Size sizeHint() const override;

protected:
  void nextCheckState() override;
  void paintFocus(render::Renderer&, const Theme&) override;
  void paint(render::Renderer& renderer, const Theme& theme) override;

private:
  float m_indicatorScale = 1.f;
  bool m_tristate = false;
  bool m_partial = false;
  Transition<float> m_mark;
  Transition<float> m_dash;
};

} // namespace glacier
