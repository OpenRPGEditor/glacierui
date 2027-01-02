#pragma once

#include "glacier/widgets/core/Widget.hpp"

#include <string>
#include <string_view>

namespace glacier {

class GroupBox : public Widget {
public:
  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "GroupBox";
  }

  explicit GroupBox(std::string title = {}, Widget* parent = nullptr);

  [[nodiscard]] std::string_view title() const noexcept {
    return m_title;
  }

  void setTitle(std::string title) {
    if (m_title != title) {
      m_title = std::move(title);
      textChanged.emit(m_title);
      updateGeometry();
    }
  }

  Signal<std::string_view> textChanged;

  [[nodiscard]] std::string_view text() const noexcept {
    return title();
  }

  void setText(std::string text) {
    setTitle(std::move(text));
  }

  static constexpr float skTitleHeight = 20.0f;

  [[nodiscard]] Rect contentsRect() const noexcept override;
  void setGeometry(const Rect& rect) override;
  [[nodiscard]] Size sizeHint() const override;

protected:
  void paint(render::Renderer& renderer, const Theme& theme) override;

private:
  std::string m_title;
};

} // namespace glacier
