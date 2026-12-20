#pragma once

#include "glacier/widgets/core/Widget.hpp"

#include <string>
#include <string_view>

namespace glacier {

class LineEdit : public Widget {
public:
  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "LineEdit";
  }

  explicit LineEdit(std::string text = {}, Widget* parent = nullptr);

  [[nodiscard]] std::string_view text() const noexcept {
    return m_text;
  }

  void setText(std::string text);

  [[nodiscard]] std::string_view placeholderText() const noexcept {
    return m_placeholder;
  }

  void setPlaceholderText(std::string placeholder) {
    m_placeholder = std::move(placeholder);
  }

  [[nodiscard]] bool isReadOnly() const noexcept {
    return m_readOnly;
  }

  void setReadOnly(bool readOnly) noexcept {
    m_readOnly = readOnly;
  }

  [[nodiscard]] Size sizeHint() const override;

  Signal<std::string_view> textChanged;

protected:
  void paint(render::Renderer& renderer, const Theme& theme) override;

private:
  std::string m_text;
  std::string m_placeholder;
  bool m_readOnly = false;
};

} // namespace glacier
