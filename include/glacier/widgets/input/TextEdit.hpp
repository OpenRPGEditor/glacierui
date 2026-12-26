#ifndef GLACIER_WIDGETS_INPUT_TEXT_EDIT_HPP
#define GLACIER_WIDGETS_INPUT_TEXT_EDIT_HPP

#include "glacier/core/Signal.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/core/UndoStack.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/input/TextCursor.hpp"
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace glacier {
namespace detail {
class PlainTextLayout;
}

// Multiline plain text. Positions are UTF-8 byte offsets at grapheme boundaries.
class TextEdit final : public Widget {
public:
  explicit TextEdit(std::string text = {}, Widget* parent = nullptr);

  ~TextEdit() override;
  TextEdit(const TextEdit&) = delete;
  TextEdit(TextEdit&&) = delete;
  TextEdit& operator=(const TextEdit&) = delete;
  TextEdit& operator=(TextEdit&&) = delete;

  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "TextEdit";
  }

  [[nodiscard]] std::string_view text() const noexcept {
    return m_text;
  }

  void setText(std::string text);

  Signal<std::string_view> textChanged;

  [[nodiscard]] std::string_view placeholderText() const noexcept {
    return m_placeholder;
  }

  void setPlaceholderText(std::string placeholder);

  [[nodiscard]] bool isReadOnly() const noexcept {
    return m_readOnly;
  }

  void setReadOnly(bool readOnly) noexcept {
    m_readOnly = readOnly;
  }

  [[nodiscard]] bool wordWrap() const noexcept {
    return m_wrap;
  }

  void setWordWrap(bool enabled);

  [[nodiscard]] size_t cursorPosition() const noexcept {
    return m_cursor.offset;
  }

  void setCursorPosition(size_t position, bool keepAnchor = false);

  [[nodiscard]] bool hasSelectedText() const noexcept {
    return m_cursor.offset != m_anchor.offset;
  }

  [[nodiscard]] std::string_view selectedText() const noexcept;

  void selectAll();

  void deselect() noexcept {
    m_anchor = m_cursor;
  }

  [[nodiscard]] bool canUndo() const noexcept {
    return !m_readOnly && m_history.canUndo();
  }

  [[nodiscard]] bool canRedo() const noexcept {
    return !m_readOnly && m_history.canRedo();
  }

  void undo();

  void redo();

  // Reusing an editor for a different record can leave the text unchanged.
  // Forget undo and redo without changing the selection or emitting textChanged.
  void clearHistory() {
    m_history.clear();
  }

  // Line numbers count the visible rows created by word wrapping.
  [[nodiscard]] size_t lineCount() const;

  [[nodiscard]] size_t firstVisibleLine() const;

  [[nodiscard]] size_t cursorLine() const;

  [[nodiscard]] Size sizeHint() const override;
  [[nodiscard]] Size minimumSizeHint() const override;

  bool handleEvent(const render::InputEvent& event);

protected:
  void paint(render::Renderer& renderer, const Theme& theme) override;

  // paint() already uses the focused border from the active style.
  void paintFocus(render::Renderer& /*renderer*/, const Theme& /*theme*/) override {}

private:
  class Change;

  [[nodiscard]] detail::PlainTextLayout& lines() const;

  void move(detail::TextCursor cursor, bool keepAnchor);

  void replace(size_t first, size_t last, std::string_view value);

  void changed();

  bool mouse(const render::InputEvent& event);

  bool key(const render::InputEvent& event);

  std::string m_text;
  std::string m_placeholder;
  std::unique_ptr<detail::PlainTextLayout> m_lines;
  std::unique_ptr<detail::PlainTextLayout> m_hint;
  UndoStack m_history;
  Margins m_padding{.left = 8, .top = 6, .right = 8, .bottom = 6};
  std::optional<float> m_column;
  detail::TextCursor m_cursor;
  detail::TextCursor m_anchor;
  bool m_readOnly{};
  bool m_wrap = true;
  bool m_dragging{};
  bool m_textHover{};
};
} // namespace glacier

#endif
