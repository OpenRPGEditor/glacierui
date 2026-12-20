#pragma once

#include "glacier/widgets/core/Widget.hpp"

#include <string>
#include <string_view>

namespace glacier {

class Label : public Widget {
public:
  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "Label";
  }

  explicit Label(std::string text = {}, Widget* parent = nullptr);

  [[nodiscard]] std::string_view text() const noexcept {
    return m_text;
  }

  void setBuddy(const Widget* target) noexcept {
    m_buddy = target ? target->objectId() : 0;
  }

  [[nodiscard]] std::uint64_t buddyId() const noexcept {
    return m_buddy;
  }

  void setText(std::string text);
  Signal<std::string_view> textChanged;

  [[nodiscard]] Size sizeHint() const override;

protected:
  void paint(render::Renderer& renderer, const Theme& theme) override;

private:
  std::uint64_t m_buddy{};
  std::string m_text;
};

} // namespace glacier
