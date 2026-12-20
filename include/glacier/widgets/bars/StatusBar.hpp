#pragma once

#include "glacier/widgets/core/Widget.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace glacier {

class StatusBar : public Widget {
public:
  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "StatusBar";
  }

  explicit StatusBar(Widget* parent = nullptr)
  : Widget(parent, "StatusBar") {}

  void showMessage(std::string message) {
    m_message = std::move(message);
  }

  void setSections(std::vector<std::string> sections) {
    m_sections = std::move(sections);
  }

  void clearMessage() {
    m_message.clear();
  }

  [[nodiscard]] std::string_view currentMessage() const noexcept {
    return m_message;
  }

  [[nodiscard]] Size sizeHint() const override {
    return {400.0f, 24.0f};
  }

protected:
  void paint(render::Renderer& renderer, const Theme& theme) override;

private:
  std::vector<std::string> m_sections;
  std::string m_message = "Ready";
};

} // namespace glacier
