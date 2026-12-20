#pragma once

#include "glacier/core/Image.hpp"
#include "glacier/widgets/buttons/AbstractButton.hpp"

#include <string>
#include <string_view>

namespace glacier {

class PushButton : public AbstractButton {
public:
  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "PushButton";
  }

  explicit PushButton(std::string text = {}, Widget* parent = nullptr);

  void setIcon(Image image);

  [[nodiscard]] const Image& icon() const noexcept {
    return m_icon;
  }

  void setIconSize(Size size);

  [[nodiscard]] Size iconSize() const noexcept {
    return m_iconSize;
  }

  [[nodiscard]] Size sizeHint() const override;

protected:
  void paint(render::Renderer& renderer, const Theme& theme) override;

private:
  friend class ToolBar;
  static Size contentSize(std::string_view text, const Image& icon, Size iconSize);
  static void drawContent(render::Renderer& renderer, const Rect& bounds, std::string_view text, const Image& icon, Size iconSize, Color ink, bool enabled, Alignment horizontal = Alignment::Center,
                          Alignment vertical = Alignment::Center);
  Image m_icon;
  Size m_iconSize{16, 16};
};

} // namespace glacier
