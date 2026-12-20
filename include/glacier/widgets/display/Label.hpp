#pragma once

#include "glacier/widgets/core/Widget.hpp"

#include <string>
#include <string_view>

namespace glacier {

class Label : public Widget {
public:
  [[nodiscard]] std::string_view styleType() const noexcept override { return "Label"; }

  explicit Label(std::string text = {}, Widget* parent = nullptr);

  [[nodiscard]] std::string_view text() const noexcept { return m_text; }

  void setText(std::string text);

  [[nodiscard]] Size sizeHint() const override;

protected:
  void paint(render::Renderer& renderer, const Theme& theme) override;

private:
  std::string m_text;
};

} // namespace glacier
