#pragma once

#include "glacier/widgets/core/Widget.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace glacier {

class ComboBox : public Widget {
public:
  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "ComboBox";
  }

  explicit ComboBox(Widget* parent = nullptr);

  void addItem(std::string item);
  void setItems(std::vector<std::string> items);

  [[nodiscard]] const std::vector<std::string>& items() const noexcept {
    return m_items;
  }

  [[nodiscard]] int currentIndex() const noexcept {
    return m_currentIndex;
  }

  void setCurrentIndex(int index);

  [[nodiscard]] std::string_view currentText() const noexcept;
  [[nodiscard]] Size sizeHint() const override;

  void showPopup(render::Renderer& renderer);
  void hidePopup();

  [[nodiscard]] bool isPopupVisible() const noexcept {
    return m_highlight >= 0;
  }

  [[nodiscard]] render::RenderWindow* popupWindow() const noexcept {
    return m_popup.get();
  }

  bool handlePopupEvent(const render::InputEvent& event);
  void pollPopupEvents();
  void renderPopup(render::Renderer& renderer, const Theme& theme, bool present = true);

  Signal<int> currentIndexChanged;

protected:
  void paint(render::Renderer& renderer, const Theme& theme) override;

private:
  void drawItems(render::Renderer& renderer, const Theme& theme, Rect bounds);
  bool popupInput(const render::InputEvent& event, bool native);
  std::shared_ptr<render::RenderWindow> m_popup;
  Rect m_popupRect{};
  int m_highlight = -1;
  int m_first = 0;
  int m_rows = 0;
  std::vector<std::string> m_items;
  int m_currentIndex = -1;
};

} // namespace glacier
