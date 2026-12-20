#pragma once

#include "glacier/widgets/core/Widget.hpp"

namespace glacier {
class LayoutEditor;

// Inspector for the selected source node. The editor must outlive this panel.
class LayoutProperties final : public Widget {
public:
  explicit LayoutProperties(LayoutEditor& editor);
  ~LayoutProperties() override;

  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "LayoutProperties";
  }

  [[nodiscard]] Size sizeHint() const override {
    return {300, 480};
  }

  void setGeometry(const Rect& rect) override;
  void render(render::Renderer& renderer, const Theme& theme) override;
  [[nodiscard]] bool isPopupVisible() const noexcept;
  // Poll before the host window so native dropdown selections commit first.
  void pollPopupEvents();
  bool handleEvent(const render::InputEvent& event);

  // A row includes its name, value and reset action. Hidden rows have no bounds.
  [[nodiscard]] Rect propertyRect(std::string_view key);

private:
  struct Model;
  std::unique_ptr<Model> m_model;
};
} // namespace glacier
