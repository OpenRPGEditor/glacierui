#pragma once

#include "glacier/layout/Layout.hpp"

#include <vector>

namespace glacier {

class BoxLayout : public Layout {
public:
  struct Item {
    Widget* widget = nullptr;
    int stretch = 0;
    Alignment alignment = Alignment::Stretch;
    float spacerSize = 0.0f;
  };

  explicit BoxLayout(Orientation orientation, Widget* owner = nullptr);

  [[nodiscard]] Orientation orientation() const noexcept {
    return m_orientation;
  }

  void addWidget(Widget* widget) override;
  void addWidget(Widget* widget, int stretch, Alignment alignment = Alignment::Stretch);
  void addStretch(int stretch = 1);
  void addSpacing(float pixels);

  [[nodiscard]] Size sizeHint() const override;
  [[nodiscard]] Size minimumSize() const override;
  [[nodiscard]] Size maximumSize() const override;
  [[nodiscard]] std::uint8_t expandingDirections() const noexcept override;
  void setGeometry(const Rect& bounds) override;

  [[nodiscard]] const std::vector<Item>& items() const noexcept {
    return m_items;
  }

private:
  Orientation m_orientation;
  std::vector<Item> m_items;
};

} // namespace glacier
