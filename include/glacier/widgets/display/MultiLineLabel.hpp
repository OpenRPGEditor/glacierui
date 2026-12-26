#ifndef GLACIER_WIDGETS_DISPLAY_MULTI_LINE_LABEL_HPP
#define GLACIER_WIDGETS_DISPLAY_MULTI_LINE_LABEL_HPP

#include "glacier/core/Signal.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>

namespace glacier {
namespace detail {
class PlainTextLayout;
}

class MultiLineLabel final : public Widget {
public:
  explicit MultiLineLabel(std::string text = {}, Widget* parent = nullptr);

  ~MultiLineLabel() override;
  MultiLineLabel(const MultiLineLabel&) = delete;
  MultiLineLabel(MultiLineLabel&&) = delete;
  MultiLineLabel& operator=(const MultiLineLabel&) = delete;
  MultiLineLabel& operator=(MultiLineLabel&&) = delete;

  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "MultiLineLabel";
  }

  [[nodiscard]] std::string_view text() const noexcept {
    return m_text;
  }

  void setText(std::string text);

  Signal<std::string_view> textChanged;

  [[nodiscard]] bool wordWrap() const noexcept {
    return m_wrap;
  }

  void setWordWrap(bool enabled);

  [[nodiscard]] bool isScrollable() const noexcept {
    return m_scrollable;
  }

  void setScrollable(bool enabled);

  [[nodiscard]] size_t lineCount() const;

  [[nodiscard]] size_t firstVisibleLine() const;

  [[nodiscard]] Size sizeHint() const override;

  bool handleEvent(const render::InputEvent& event);

protected:
  void paint(render::Renderer& renderer, const Theme& theme) override;

private:
  [[nodiscard]] detail::PlainTextLayout& lines() const;

  std::string m_text;
  std::unique_ptr<detail::PlainTextLayout> m_lines;
  bool m_wrap = true;
  bool m_scrollable{};
};
} // namespace glacier

#endif
