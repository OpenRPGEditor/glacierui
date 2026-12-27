#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/core/UndoStack.hpp"
#include "glacier/util/Utilities.hpp"
#include "widgets/input/TextSelection.hpp"
#include <cstddef>
#include <memory>
#include <string_view>
#include <utility>

namespace glacier {

class LineEdit::Change final : public UndoCommand {
public:
  Change(LineEdit& field, size_t start, size_t anchor, std::string_view text)
  : m_field(&field)
  , m_start(start)
  , m_cursor(field.m_cursor)
  , m_anchor(anchor)
  , m_before(field.selectedText())
  , m_after(text) {}

  void undo() override {
    m_field->m_text.replace(m_start, m_after.size(), m_before);
    m_field->m_cursor = m_cursor;
    m_field->m_anchor = m_anchor;
  }

  void redo() override {
    m_field->m_text.replace(m_start, m_before.size(), m_after);
    m_field->m_cursor = m_field->m_anchor = m_start + m_after.size();
  }

private:
  LineEdit* m_field;
  size_t m_start;
  size_t m_cursor;
  size_t m_anchor;
  std::string m_before;
  std::string m_after;
};

LineEdit::LineEdit(std::string text, Widget* parent)
: Widget(parent)
, m_text(std::move(text)) {
  m_cursor = m_anchor = m_text.size();
  SizePolicy policy(SizePolicy::Expanding, SizePolicy::Fixed, SizePolicy::ControlType::LineEdit);
  setSizePolicy(policy);
}

LineEdit::~LineEdit() = default;

bool LineEdit::canUndo() const noexcept {
  return !m_readOnly && m_history && m_history->canUndo();
}

bool LineEdit::canRedo() const noexcept {
  return !m_readOnly && m_history && m_history->canRedo();
}

void LineEdit::undo() {
  if (canUndo()) {
    m_history->undo();
    changed();
  }
}

void LineEdit::redo() {
  if (canRedo()) {
    m_history->redo();
    changed();
  }
}

void LineEdit::clearHistory() {
  m_history.reset();
}

void LineEdit::changed() {
  updateGeometry();
  textChanged.emit(m_text);
}

void LineEdit::setText(std::string text) {
  if (m_text != text) {
    m_text = std::move(text);
    m_cursor = m_anchor = m_text.size();
    clearHistory();
    changed();
  }
}

std::string_view LineEdit::selectedText() const noexcept {
  return detail::selectedText(m_text, m_cursor, m_anchor);
}

void LineEdit::replaceSelection(std::string_view text, size_t previousAnchor) {
  const size_t start = util::min(m_cursor, m_anchor);
  const auto selection = selectedText();
  if (selection == text) {
    m_cursor = m_anchor = start + text.size();
    return;
  }

  if (!m_history) {
    m_history = std::make_unique<UndoStack>();
  }

  m_history->push(std::make_unique<Change>(*this, start, previousAnchor, text));
  changed();
}

bool LineEdit::handleEvent(const render::InputEvent& event) {
  using enum render::InputEventType;
  if (event.type == FocusLost) {
    deselect();
    setFocused(false);
    return false;
  }

  if (!isEnabled() || !isVisible()) {
    return false;
  }

  if (event.type == MouseDown && event.button == 1) {
    setFocused(geometry().contains({event.x, event.y}));
    m_anchor = m_cursor = m_text.size();
    return isFocused();
  }

  if (!isFocused()) {
    return false;
  }

  if (event.type == KeyHome || event.type == KeyEnd) {
    m_cursor = event.type == KeyHome ? 0 : m_text.size();
    if (!event.shift) {
      deselect();
    }

    return true;
  }

  if (event.type == KeyUndo) {
    undo();
    return !m_readOnly;
  }

  if (event.type == KeyRedo) {
    redo();
    return !m_readOnly;
  }

  // Delete and Backspace temporarily select a code point before replacement.
  const size_t previousAnchor = m_anchor;
  return detail::editText(event, m_text, m_cursor, m_anchor, m_readOnly, [&](std::string_view text) {
    if (text.find_first_of("\r\n") == text.npos) {
      replaceSelection(text, previousAnchor);
      return;
    }

    std::string line;
    line.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
      if (text[i] == '\r' && i + 1 < text.size() && text[i + 1] == '\n') {
        ++i;
      }

      line += text[i] == '\r' || text[i] == '\n' ? ' ' : text[i];
    }

    replaceSelection(line, previousAnchor);
  });
}

Size LineEdit::sizeHint() const {
  const std::string_view sample = m_text.empty() ? std::string_view(m_placeholder) : std::string_view(m_text);
  const float preferredW = util::max(measureDefaultText(sample).width + 20.0f, 140.0f);
  const float preferredH = 28.0f;
  return Size{preferredW, preferredH}.expandedTo(minimumSize()).boundedTo(maximumSize());
}

void LineEdit::paint(render::Renderer& renderer, const Theme& theme) {
  if (isHovered() && isEnabled()) {
    renderer.requestCursor(Cursor::Shape::Text);
  }

  const WidgetState st = interactionState();
  const bool focused = isFocused() && isEnabled();
  const Color fill = isEnabled() ? theme.palette.base : theme.palette.windowBg;
  const Color border = focused                    ? theme.palette.focusBorder.value_or(theme.palette.accent)
                       : st == WidgetState::Hover ? theme.palette.hoverBorder.value_or(theme.palette.accentHover)
                                                  : theme.palette.border;
  const Rect& g = geometry();

  const Color textCol = (st == WidgetState::Disabled) ? theme.palette.textDisabled : (m_text.empty() ? theme.palette.textSecondary : theme.palette.viewText.value_or(theme.palette.textPrimary));
  const auto style = animatedStyle(renderer, theme, "LineEdit", {textCol, fill, border, theme.metrics.borderWidth * (focused ? 2.f : 1.f), theme.metrics.cornerRadius}, focused);
  renderer.drawRect(g, style.background, style.border, style.radius, style.borderWidth);
  const Rect inner = util::rectInset(g, Margins{theme.metrics.framePaddingX, 2.0f, theme.metrics.framePaddingX, 2.0f});
  const std::string_view display = m_text.empty() ? std::string_view(m_placeholder) : std::string_view(m_text);
  const Size textSize = renderer.measureText(display);
  const bool rtl = TextShaper::detectDirection(display) == TextDirection::RightToLeft;
  const auto width = [&](size_t position) {
    return position == 0 ? 0.f : position == m_text.size() ? textSize.width : renderer.measureText(display.substr(0, position)).width;
  };

  const float caret = width(m_cursor);
  const float scroll = focused ? util::max(0.f, caret - util::max(0.f, inner.width - 2.f)) : 0.f;
  const float textX = rtl ? inner.right() - textSize.width + scroll : inner.x - scroll;
  const auto offset = [&](float advance) {
    return rtl ? textX + textSize.width - advance : textX + advance;
  };

  renderer.pushClipRect(inner);
  const Vec2 textPos{textX, util::centerTextInRect(inner, textSize).y};
  if (!focused || !hasSelectedText() || selectedText().size() != m_text.size()) {
    renderer.drawText(textPos, display, style.foreground);
  }

  if (focused && hasSelectedText()) {
    const auto left = offset(caret), right = offset(width(m_anchor));
    const Rect selected{util::min(left, right), textPos.y, util::abs(right - left), textSize.height};
    renderer.drawRectFilled(selected, theme.palette.accent);
    renderer.pushClipRect(selected);
    renderer.drawText(textPos, display, theme.palette.accentText);
    renderer.popClipRect();
  } else if (focused && !m_readOnly) {
    const float caretX = util::clamp(offset(caret) + (rtl ? -2.f : 1.f), inner.x, util::max(inner.x, inner.right() - 2.0f));
    const float caretH = util::max(10.0f, util::min(inner.height, renderer.measureText("M").height));
    const float caretY = util::rectCenter(inner).y - caretH * 0.5f;
    renderer.drawRectFilled({caretX, caretY, 1.5f, caretH}, theme.palette.accent, 0.0f);
  }

  renderer.popClipRect();
}

} // namespace glacier
