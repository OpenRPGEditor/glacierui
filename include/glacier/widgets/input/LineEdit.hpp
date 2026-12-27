#pragma once

#include "glacier/widgets/core/Widget.hpp"

#include <memory>
#include <string>
#include <string_view>

namespace glacier {

class UndoStack;

class LineEdit : public Widget {
public:
  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "LineEdit";
  }

  explicit LineEdit(std::string text = {}, Widget* parent = nullptr);

  ~LineEdit() override;

  [[nodiscard]] bool canUndo() const noexcept;
  [[nodiscard]] bool canRedo() const noexcept;
  void undo();
  void redo();
  void clearHistory();

  [[nodiscard]] std::string_view text() const noexcept {
    return m_text;
  }

  void setText(std::string text);

  void selectAll() noexcept {
    m_anchor = 0;
    m_cursor = m_text.size();
  }

  void deselect() noexcept {
    m_anchor = m_cursor;
  }

  [[nodiscard]] bool hasSelectedText() const noexcept {
    return m_anchor != m_cursor;
  }

  [[nodiscard]] std::string_view selectedText() const noexcept;

  [[nodiscard]] size_t cursorPosition() const noexcept {
    return m_cursor;
  }

  bool handleEvent(const render::InputEvent& event);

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
  class Change;

  void replaceSelection(std::string_view text, size_t previousAnchor);
  void changed();

  std::unique_ptr<UndoStack> m_history;
  std::string m_text;
  std::string m_placeholder;
  size_t m_cursor = 0;
  size_t m_anchor = 0;
  bool m_readOnly = false;
};

} // namespace glacier
