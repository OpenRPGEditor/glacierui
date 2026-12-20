#pragma once
#include "glacier/widgets/core/Widget.hpp"

namespace glacier {
class AbstractButton : public Widget {
public:
  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "AbstractButton";
  }

  [[nodiscard]] std::string_view text() const noexcept {
    return m_text;
  }

  void setText(std::string text);
  Signal<std::string_view> textChanged;

  // Leading and trailing mean left and right horizontally, top and bottom vertically.
  void setHorizontalTextAlignment(Alignment alignment) noexcept {
    if (alignment != Alignment::Stretch) {
      m_horizontal = alignment;
    }
  }

  void setVerticalTextAlignment(Alignment alignment) noexcept {
    if (alignment != Alignment::Stretch) {
      m_vertical = alignment;
    }
  }

  void setTextAlignment(Alignment horizontal, Alignment vertical = Alignment::Center) noexcept {
    setHorizontalTextAlignment(horizontal);
    setVerticalTextAlignment(vertical);
  }

  [[nodiscard]] Alignment horizontalTextAlignment() const noexcept {
    return m_horizontal;
  }

  [[nodiscard]] Alignment verticalTextAlignment() const noexcept {
    return m_vertical;
  }

  void setGeometry(const Rect& rect) override;

  [[nodiscard]] bool isChecked() const noexcept {
    return m_checked;
  }

  [[nodiscard]] bool isCheckable() const noexcept {
    return m_checkable;
  }

  void setCheckable(bool enabled);
  virtual void setChecked(bool checked);
  void click();
  Signal<> clicked;
  Signal<bool> toggled;

protected:
  AbstractButton(std::string text, Widget* parent, bool checkable);

  static Size captionSize(std::string_view text);
  static Vec2 alignedOrigin(Rect bounds, Size size, Alignment horizontal, Alignment vertical);
  static void drawCaption(render::Renderer& renderer, Rect bounds, std::string_view text, Color color, Alignment horizontal, Alignment vertical);

  virtual void nextCheckState() {
    setChecked(nextChecked());
  }

  virtual bool nextChecked() const {
    return !m_checked;
  }

  std::string m_text;
  bool m_checked = false;

private:
  bool m_checkable;
  Alignment m_horizontal = Alignment::Leading;
  Alignment m_vertical = Alignment::Center;
};
} // namespace glacier
