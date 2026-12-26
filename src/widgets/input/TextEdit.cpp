#include "glacier/widgets/input/TextEdit.hpp"
#include "glacier/core/Cursor.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/core/UndoStack.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "widgets/input/PlainTextLayoutPriv.hpp"
#include "widgets/input/TextSelection.hpp"
#include <algorithm>
#include <cstddef>
#include <memory>
#include <string_view>
#include <utility>

namespace glacier {

// History stores only the replaced range. Emit textChanged after the
// stack finishes moving its index so callbacks can safely edit again.
class TextEdit::Change final : public UndoCommand {
public:
  Change(TextEdit& edit, size_t first, size_t last, std::string_view value)
  : m_edit(&edit)
  , m_start(first)
  , m_cursor(edit.m_cursor)
  , m_anchor(edit.m_anchor)
  , m_before(edit.m_text.substr(first, last - first))
  , m_after(value) {}

  void undo() override {
    m_edit->m_text.replace(m_start, m_after.size(), m_before);
    m_edit->m_cursor = m_cursor;
    m_edit->m_anchor = m_anchor;
  }

  void redo() override {
    m_edit->m_text.replace(m_start, m_before.size(), m_after);
    m_edit->m_cursor = m_edit->m_anchor = {.offset = m_start + m_after.size()};
  }

private:
  TextEdit* m_edit;
  size_t m_start;
  detail::TextCursor m_cursor;
  detail::TextCursor m_anchor;
  std::string m_before;
  std::string m_after;
};

TextEdit::TextEdit(std::string text, Widget* parent)
: Widget(parent)
, m_text(std::move(text))
, m_lines(std::make_unique<detail::PlainTextLayout>(m_text)) {
  setSizePolicy({SizePolicy::Expanding, SizePolicy::Expanding, SizePolicy::ControlType::LineEdit});
  setTabStop(true);
}

TextEdit::~TextEdit() = default;

void TextEdit::setText(std::string text) {
  if (text == m_text) {
    return;
  }

  m_text = std::move(text);
  m_cursor = m_anchor = {};
  m_dragging = false;
  m_column.reset();
  m_history.clear();
  m_lines->reset();
  updateGeometry();
  textChanged.emit(m_text);
}

void TextEdit::setPlaceholderText(std::string placeholder) {
  if (m_placeholder != placeholder) {
    m_placeholder = std::move(placeholder);
    m_hint = m_placeholder.empty() ? nullptr : std::make_unique<detail::PlainTextLayout>(m_placeholder);
  }
}

void TextEdit::setWordWrap(bool enabled) {
  if (m_wrap != enabled) {
    m_wrap = enabled;
    m_column.reset();
    lines().reveal(m_cursor);
    updateGeometry();
  }
}

detail::PlainTextLayout& TextEdit::lines() const {
  // Compact previews can be shorter than a line plus both frame margins.
  // Hit testing and painting must use the same reduced inset.
  auto padding = m_padding;
  const float room = util::max(0.F, geometry().height - m_lines->preferredLineHeight());
  if (room < padding.vertical()) {
    padding.top = padding.bottom = room * .5f;
  }

  m_lines->format(geometry().inset(padding), m_wrap, true, isRightToLeft());
  return *m_lines;
}

size_t TextEdit::lineCount() const {
  return lines().count();
}

size_t TextEdit::firstVisibleLine() const {
  return lines().first();
}

size_t TextEdit::cursorLine() const {
  return lines().lineAt(m_cursor);
}

Size TextEdit::sizeHint() const {
  return Size{.width = 280, .height = (5 * m_lines->preferredLineHeight()) + m_padding.vertical()}.expandedTo(minimumSize()).boundedTo(maximumSize());
}

Size TextEdit::minimumSizeHint() const {
  return Size{.width = m_padding.horizontal() + 1, .height = m_lines->preferredLineHeight() + m_padding.vertical()}.expandedTo(minimumSize()).boundedTo(maximumSize());
}

std::string_view TextEdit::selectedText() const noexcept {
  return detail::selectedText(m_text, m_cursor.offset, m_anchor.offset);
}

void TextEdit::selectAll() {
  m_anchor = {};
  move({.offset = m_text.size()}, true);
}

void TextEdit::setCursorPosition(size_t position, bool keepAnchor) {
  move({.offset = lines().snap(position)}, keepAnchor);
}

void TextEdit::move(detail::TextCursor cursor, bool keepAnchor) {
  m_cursor = cursor;
  m_column.reset();
  if (!keepAnchor) {
    deselect();
  }

  lines().reveal(m_cursor);
}

void TextEdit::replace(size_t first, size_t last, std::string_view value) {
  if (m_readOnly) {
    return;
  }

  if (text().substr(first, last - first) == value) {
    move({.offset = last}, false);
    return;
  }

  m_history.push(std::make_unique<Change>(*this, first, last, value));
  changed();
}

void TextEdit::changed() {
  m_lines->invalidate();
  m_column.reset();
  auto& layout = lines();
  // Inserting or deleting a character may join the surrounding graphemes.
  if (layout.snap(m_cursor.offset) != m_cursor.offset) {
    m_cursor = m_anchor = {.offset = layout.step(m_cursor.offset, true)};
  }

  layout.reveal(m_cursor);
  updateGeometry();
  textChanged.emit(m_text);
}

void TextEdit::undo() {
  if (canUndo()) {
    m_history.undo();
    changed();
  }
}

void TextEdit::redo() {
  if (canRedo()) {
    m_history.redo();
    changed();
  }
}

bool TextEdit::mouse(const render::InputEvent& event) {
  using enum render::InputEventType;
  auto& layout = lines();
  const Vec2 point{.x = event.x, .y = event.y};
  if (event.type == MouseLeave || event.type == FocusLost) {
    setHovered(false);
    m_textHover = false;
  } else if (event.type != MouseWheel) {
    setHovered(geometry().contains(point));
    m_textHover = layout.bounds().contains(point);
  }

  if (event.type == FocusLost) {
    m_dragging = false;
    setFocused(false);
  } else if (event.type == MouseDown && event.button == 1) {
    m_dragging = false;
    setFocused(isHovered());
  } else if (!isFocused() || (event.type == MouseMove && event.leftButtonHeld == false)) {
    m_dragging = false;
  }

  if (!m_dragging && layout.scroll(event, isHovered())) {
    if (event.type != MouseWheel) {
      m_textHover = false;
    }

    return true;
  }

  if (event.type == MouseDown && event.button == 1 && isFocused()) {
    const auto hit = layout.hit(point);
    if (event.clicks >= 3) {
      const auto& row = layout.row(layout.lineAt(hit));
      m_anchor = {.offset = row.start};
      move({.offset = row.end, .previousRow = true}, true);
    } else if (event.clicks == 2) {
      const auto [first, last] = layout.wordAt(hit);
      m_anchor = {.offset = first};
      move({.offset = last}, true);
    } else {
      move(hit, event.shift);
      m_dragging = true;
    }

    return true;
  }

  if (m_dragging && (event.type == MouseMove || (event.type == MouseUp && event.button == 1))) {
    const auto hit = layout.hit(point);
    move(hit, true);
    m_dragging = event.type != MouseUp;
    return true;
  }

  return false;
}

bool TextEdit::key(const render::InputEvent& event) {
  using enum render::InputEventType;
  auto const& layout = lines();
  const auto [first, last] = std::minmax(m_cursor.offset, m_anchor.offset);
  switch (detail::textKey(event, hasSelectedText())) {
  case KeyUndo:
    undo();
    return !m_readOnly;
  case KeyRedo:
    redo();
    return !m_readOnly;
  case KeyEnter:
    replace(first, last, "\n");
    return !m_readOnly;
  case KeyBackspace:
  case KeyDelete:
    if (hasSelectedText()) {
      replace(first, last, {});
    } else if (event.type == KeyDelete) {
      replace(m_cursor.offset, layout.step(m_cursor.offset, true), {});
    } else {
      replace(layout.step(m_cursor.offset, false), m_cursor.offset, {});
    }

    return !m_readOnly;
  case KeyLeft:
  case KeyRight:
    move(layout.horizontal(m_cursor, m_anchor, event), event.shift);
    return true;
  case KeyHome:
  case KeyEnd: {
    const bool end = event.type == KeyEnd;
    const auto& row = layout.row(cursorLine());
    if (event.control) {
      move({.offset = end ? m_text.size() : 0}, event.shift);
    } else {
      move({.offset = end ? row.end : row.start, .previousRow = end}, event.shift);
    }

    return true;
  }
  case KeyUp:
  case KeyDown: {
    const float column = m_column.value_or(layout.column(m_cursor));
    const int delta = event.type == KeyDown ? 1 : -1;
    const int line = std::clamp(static_cast<int>(cursorLine()) + delta, 0, static_cast<int>(layout.count()) - 1);
    const auto hit = layout.at(static_cast<size_t>(line), column);
    move(hit, event.shift);
    m_column = column;
    return true;
  }
  case KeySelectAll:
    selectAll();
    return true;
  default:
    return detail::editText(event, m_text, m_cursor.offset, m_anchor.offset, m_readOnly, [&](std::string_view value) {
      replace(first, last, value);
    });
  }
}

bool TextEdit::handleEvent(const render::InputEvent& event) {
  using enum render::InputEventType;
  if (!isVisible() || !isEnabled()) {
    m_dragging = false;
    return false;
  }

  switch (event.type) {
  case FocusLost:
  case MouseMove:
  case MouseDown:
  case MouseUp:
  case MouseLeave:
  case MouseWheel:
    return mouse(event);
  default:
    return isFocused() && key(event);
  }
}

void TextEdit::paint(render::Renderer& renderer, const Theme& theme) {
  if (m_textHover && isHovered() && isEnabled()) {
    renderer.requestCursor(Cursor::Shape::Text);
  }

  const auto& palette = theme.palette;
  const auto& metrics = theme.metrics;
  const bool focused = isFocused() && isEnabled();
  const auto fill = isEnabled() ? palette.base : palette.windowBg;
  const auto idle = interactionState() == WidgetState::Hover ? palette.hoverBorder.value_or(palette.accentHover) : palette.border;
  const auto border = focused ? palette.focusBorder.value_or(palette.accent) : idle;
  const auto ink = m_text.empty() ? palette.textSecondary : palette.viewText.value_or(palette.textPrimary);
  const auto color = isEnabled() ? ink : palette.textDisabled;
  const auto style = animatedStyle(renderer, theme, styleType(),
                                   {.foreground = color, .background = fill, .border = border, .borderWidth = metrics.borderWidth * (focused ? 2.F : 1.F), .radius = metrics.cornerRadius}, focused);
  renderer.drawRect(geometry(), style.background, style.border, style.radius, style.borderWidth);
  m_padding = {.left = metrics.framePaddingX, .top = metrics.framePaddingY, .right = metrics.framePaddingX, .bottom = metrics.framePaddingY};
  auto const& layout = lines();
  if (m_text.empty() && m_hint) {
    m_hint->format(layout.bounds(), m_wrap, false, isRightToLeft());
    m_hint->paint(renderer, theme, style.foreground, {}, 0, false);
  }

  layout.paint(renderer, theme, style.foreground, m_cursor, focused ? m_anchor.offset : m_cursor.offset, focused && !m_readOnly && !hasSelectedText());
}
} // namespace glacier
