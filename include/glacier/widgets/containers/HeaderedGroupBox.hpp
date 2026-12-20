#pragma once
#include "glacier/widgets/buttons/CheckBox.hpp"
#include "glacier/widgets/containers/GroupBox.hpp"

namespace glacier {
class HeaderedGroupBox final : public GroupBox {
public:
  explicit HeaderedGroupBox(std::string title = {}, Widget* parent = nullptr);
  void setTitle(std::string title);

  void setText(std::string text) {
    setTitle(std::move(text));
  }

  void setInlineHeaderWidth(float width) {
    m_inlineWidth = width;
    setGeometry(geometry());
  }

  void setCheckable(bool enabled);

  [[nodiscard]] bool isCheckable() const noexcept {
    return m_toggle->isVisible();
  }

  [[nodiscard]] bool isChecked() const noexcept {
    return isCheckable() && m_toggle->isChecked();
  }

  void setChecked(bool checked);
  Signal<bool> toggled;
  Signal<bool> clicked;
  bool handleEvent(const render::InputEvent& event);
  void setGeometry(const Rect& rect) override;
  [[nodiscard]] Rect contentsRect() const noexcept override;
  [[nodiscard]] Size sizeHint() const override;

protected:
  bool allowsChildInput(const Widget& child) const noexcept override;
  void paint(render::Renderer& renderer, const Theme& theme) override;

private:
  [[nodiscard]] bool hasHeader() const {
    return isCheckable() || !title().empty();
  }

  float m_inlineWidth{};
  CheckBox* m_toggle;
};
} // namespace glacier
