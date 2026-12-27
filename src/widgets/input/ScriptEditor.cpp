#include "glacier/widgets/input/ScriptEditor.hpp"
#include "glacier/core/Resource.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/util/Utilities.hpp"
#include "widgets/input/TextSelection.hpp"
#include <algorithm>
#include <cctype>
#include <cstddef>
#include <fstream>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace glacier {
std::optional<LanguageDefinition> LanguageDefinition::parse(std::string_view json) {
  const auto root = nlohmann::ordered_json::parse(json, nullptr, false);
  if (!root.is_object() || !root.contains("name") || !root["name"].is_string()) {
    return {};
  }

  LanguageDefinition definition;
  definition.name = root["name"].get<std::string>();
  for (auto [key, value] : {std::pair{"lineComment", &definition.lineComment}, std::pair{"quotes", &definition.quotes}}) {
    if (!root.contains(key)) {
      continue;
    }

    if (!root[key].is_string()) {
      return {};
    }

    *value = root[key].get<std::string>();
  }

  if (root.contains("markdown")) {
    if (!root["markdown"].is_boolean()) {
      return {};
    }

    definition.markdown = root["markdown"].get<bool>();
  }

  if (root.contains("keywords")) {
    if (!root["keywords"].is_array()) {
      return {};
    }

    for (const auto& word : root["keywords"]) {
      if (!word.is_string()) {
        return {};
      }

      definition.keywords.insert(word.get<std::string>());
    }
  }

  if (root.contains("indentation")) {
    const auto& spaces = root["indentation"];
    if (!spaces.is_number_integer() || spaces < 1 || spaces > 16) {
      return {};
    }

    definition.indentation = spaces.get<unsigned>();
  }

  return definition;
}

std::optional<LanguageDefinition> LanguageDefinition::load(const std::filesystem::path& path) {
  if (auto bytes = Resource::read(path.generic_string())) {
    return parse(std::string(bytes->begin(), bytes->end()));
  }

  std::ifstream in(path);
  if (!in) {
    return {};
  }

  return parse(std::string(std::istreambuf_iterator<char>(in), {}));
}

namespace {
// Return the end and ink of one inline span. Delimiters remain visible in source.
std::pair<size_t, Color> markdownSpan(std::string_view line, size_t start, const Palette& p) {
  const auto token = line.substr(start);
  if (!start) {
    const auto level = line.find_first_not_of('#');
    if (level >= 1 && level <= 6 && level < line.size() && line[level] == ' ') {
      return {line.size(), p.accent};
    }

    if (line.starts_with("- ") || line.starts_with("* ") || line.starts_with("> ") || line.starts_with("+ ")) {
      return {2, p.warning};
    }
  }

  if (start && line[start - 1] == ']' && token.front() == '(') {
    const auto stop = line.find(')', start + 2);
    if (stop != line.npos) {
      return {stop + 1, p.success};
    }
  }

  if (token.front() == '[') {
    const auto stop = line.find("](", start + 1);
    if (stop != line.npos) {
      return {stop + 1, p.accent};
    }
  }

  if (token.front() == '`' || token.front() == '*' || token.front() == '_') {
    const auto count = token.starts_with("**") || token.starts_with("__") ? 2u : 1u;
    const auto stop = line.find(token.substr(0, count), start + count);
    if (stop != line.npos) {
      return {stop + count, token.front() == '`' ? p.success : p.warning};
    }
  }

  const auto next = line.find_first_of("[]`*_", start + 1);
  return {next == line.npos ? line.size() : next, p.textPrimary};
}
} // namespace

ScriptEditor::ScriptEditor(Widget* parent)
: Widget(parent, "ScriptEditor") {}

void ScriptEditor::setLanguage(LanguageDefinition language) {
  setTypeResolver({});
  m_language = std::move(language);
}

void ScriptEditor::setTypeResolver(ScriptTypeResolver resolver) {
  hideCompletion();
  m_resolver = std::move(resolver);
}

ScriptResolution ScriptEditor::resolveAt(size_t position) const {
  const auto boundary = [this](size_t offset) {
    return offset == m_text.size() || (offset < m_text.size() && (static_cast<unsigned char>(m_text.at(offset)) & 0xc0U) != 0x80U);
  };

  if (!m_resolver || !boundary(position)) {
    return {};
  }

  auto result = m_resolver(m_text, position);
  if (result.begin > position || result.end < position || !boundary(result.begin) || !boundary(result.end) || std::string_view(m_text).substr(result.begin, result.end - result.begin).contains('\n')) {
    return {};
  }

  std::erase_if(result.suggestions, [](const auto& entry) {
    return entry.name.empty() || entry.name.find_first_of("\r\n") != std::string::npos;
  });

  return result;
}

bool ScriptEditor::completionVisible() const {
  return isVisible() && isEnabled() && isFocused() && !m_popup.result.suggestions.empty();
}

void ScriptEditor::hideCompletion() noexcept {
  m_popup = {};
}

bool ScriptEditor::requestCompletion() {
  return showCompletion(false);
}

bool ScriptEditor::showCompletion(bool automatic) {
  hideCompletion();
  if (!m_resolver || !isVisible() || !isEnabled() || !isFocused() || hasSelectedText()) {
    return false;
  }

  auto result = resolveAt(m_cursor);
  if (result.suggestions.empty()) {
    return false;
  }

  if (automatic) {
    const auto prefix = std::string_view(m_text).substr(result.begin, m_cursor - result.begin);
    if ((prefix.size() < 2 && !result.member) || (result.suggestions.size() == 1 && result.suggestions.front().name == prefix && m_cursor == result.end)) {
      return false;
    }
  }

  reveal();
  m_popup.result = std::move(result);
  return true;
}

void ScriptEditor::acceptCompletion(int index) {
  auto result = std::move(m_popup.result);
  hideCompletion();
  if (index < 0 || static_cast<std::size_t>(index) >= result.suggestions.size()) {
    return;
  }

  m_anchor = result.begin;
  m_cursor = result.end;
  replaceSelection(result.suggestions.at(static_cast<std::size_t>(index)).name);
  reveal();
}

bool ScriptEditor::completionEvent(const render::InputEvent& event) {
  using enum render::InputEventType;
  if (!completionVisible()) {
    hideCompletion();
    return false;
  }

  const auto count = static_cast<int>(m_popup.result.suggestions.size());
  const auto hit = [&] {
    if (!m_popup.bounds.contains({.x = event.x, .y = event.y}) || m_popup.rowHeight <= 0) {
      return -1;
    }

    const int row = static_cast<int>((event.y - m_popup.bounds.y) / m_popup.rowHeight);
    return row < m_popup.rows ? row + m_popup.first : -1;
  };

  switch (event.type) {
  case KeyEscape:
    hideCompletion();
    return true;
  case KeyUp:
  case KeyDown:
    if (event.alt || event.control || event.shift) {
      hideCompletion();
      return false;
    }

    m_popup.current = (m_popup.current + (event.type == KeyDown ? 1 : count - 1)) % count;
    m_popup.hovered = -1;
    return true;
  case KeyEnter:
  case KeyTab:
    if (!event.alt && !event.control && !event.shift) {
      acceptCompletion(m_popup.current);
      return true;
    }

    hideCompletion();
    return false;
  case MouseMove:
    m_popup.hovered = hit();
    if (event.leftButtonHeld == false) {
      m_popup.pressed = -1;
    }

    return m_popup.hovered >= 0 || m_popup.pressed >= 0;
  case MouseDown:
    m_popup.pressed = event.button == 1 ? hit() : -1;
    if (m_popup.pressed >= 0) {
      return true;
    }

    hideCompletion();
    return false;
  case MouseUp:
    if (event.button == 1 && m_popup.pressed >= 0) {
      const auto pressed = std::exchange(m_popup.pressed, -1);
      if (pressed == hit()) {
        acceptCompletion(pressed);
      }

      return true;
    }

    return false;
  case MouseLeave:
    m_popup.hovered = -1;
    m_popup.pressed = -1;
    return false;
  case MouseWheel:
    if (m_popup.hovered >= 0) {
      m_popup.current = util::clamp(m_popup.current - static_cast<int>(event.y), 0, count - 1);
      return true;
    }

    hideCompletion();
    return false;
  case KeySelectAll:
  case KeyHome:
  case KeyEnd:
  case KeyLeft:
  case KeyRight:
  case KeyCut:
  case KeyPaste:
  case FocusLost:
    hideCompletion();
    return false;
  default:
    return false;
  }
}

void ScriptEditor::indexLines() {
  m_lines.assign(1, 0);
  for (size_t i = 0; i < m_text.size(); ++i) {
    if (m_text[i] == '\n') {
      m_lines.push_back(i + 1);
    }
  }
}

size_t ScriptEditor::row() const {
  return std::upper_bound(m_lines.begin(), m_lines.end(), m_cursor) - m_lines.begin() - 1;
}

std::string_view ScriptEditor::line(size_t i) const {
  const auto end = i + 1 < m_lines.size() ? m_lines[i + 1] - 1 : m_text.size();
  return std::string_view(m_text).substr(m_lines[i], end - m_lines[i]);
}

void ScriptEditor::setText(std::string text) {
  hideCompletion();
  m_text = std::move(text);
  indexLines();
  m_first = m_cursor = m_anchor = 0;
  m_scroll = 0;
  textChanged.emit(m_text);
}

void ScriptEditor::selectAll() {
  hideCompletion();
  m_anchor = 0;
  m_cursor = m_text.size();
  reveal();
}

std::string_view ScriptEditor::selectedText() const noexcept {
  return detail::selectedText(m_text, m_cursor, m_anchor);
}

void ScriptEditor::replaceSelection(std::string_view text) {
  hideCompletion();
  auto start = util::min(m_anchor, m_cursor);
  if (selectedText() == text) {
    m_anchor = m_cursor = start + text.size();
    return;
  }

  m_text.replace(start, util::max(m_anchor, m_cursor) - start, text);
  m_anchor = m_cursor = start + text.size();
  indexLines();
  textChanged.emit(m_text);
}

void ScriptEditor::setLineNumbersVisible(bool visible) {
  if (m_lineNumbers == visible) {
    return;
  }

  m_lineNumbers = visible;
  m_gutter = visible ? measureDefaultText(std::to_string(m_lines.size())).width + 24 : 8;
  reveal();
}

void ScriptEditor::goToLine(size_t index) {
  hideCompletion();
  m_cursor = m_anchor = m_lines[util::min(index, m_lines.size() - 1)];
  reveal();
}

void ScriptEditor::goToLocation(std::size_t number, std::size_t column) {
  hideCompletion();
  const auto index = util::clamp(number, std::size_t{1}, m_lines.size()) - 1;
  const auto content = line(index);
  std::size_t offset{};
  for (std::size_t current = 1; current < column && offset < content.size(); ++current) {
    offset = detail::advanceText(content, offset, true);
  }

  m_cursor = m_anchor = m_lines.at(index) + offset;
  setFocused(isVisible() && isEnabled());
  reveal();
}

void ScriptEditor::reveal() {
  const auto current = row();
  const auto visible = size_t(util::max(1.f, (geometry().height - 10) / m_height));
  if (current < m_first) {
    m_first = current;
  } else if (current >= m_first + visible) {
    m_first = current - visible + 1;
  }

  const float x = measureDefaultText(line(current).substr(0, m_cursor - m_lines[current])).width;
  m_scroll = util::clamp(m_scroll, util::max(0.f, x - util::max(0.f, geometry().width - m_gutter - 10)), x);
}

bool ScriptEditor::handleEvent(const render::InputEvent& event) {
  using enum render::InputEventType;
  if (!isVisible() || !isEnabled()) {
    hideCompletion();
    return false;
  }

  if (event.type == FocusLost) {
    hideCompletion();
    setFocused(false);
  }

  if (m_resolver && isFocused() && event.type == KeySpace && event.control && !event.shift && !event.alt) {
    requestCompletion();
    return true;
  }

  if (!m_popup.result.suggestions.empty() && completionEvent(event)) {
    return true;
  }

  if (event.type == MouseDown && event.button == 1) {
    setFocused(geometry().contains({event.x, event.y}));
    if (!isFocused()) {
      return false;
    }

    const auto index = util::min(m_lines.size() - 1, m_first + size_t(util::max(0.f, (event.y - geometry().y - 5) / m_height)));
    const auto content = line(index);
    const float target = event.x - geometry().x - m_gutter + m_scroll;
    size_t pos = 0;
    while (pos < content.size()) {
      const auto next = detail::advanceText(content, pos, true);
      if (measureDefaultText(content.substr(0, next)).width > target) {
        break;
      }

      pos = next;
    }

    m_cursor = m_lines[index] + pos;
  } else if (!isFocused()) {
    return false;
  } else {
    const bool refresh = completionVisible() && (event.type == KeyBackspace || event.type == KeyDelete);
    if (detail::editText(event, m_text, m_cursor, m_anchor, false, [&](std::string_view text) {
          replaceSelection(text);
        })) {
      reveal();
      if (m_resolver && (refresh || (event.type == TextInput && !event.text.empty()))) {
        showCompletion(true);
      }

      return true;
    }

    const auto current = row();
    switch (event.type) {
    case MouseWheel:
      m_first = static_cast<size_t>(util::clamp(int(m_first) - int(event.y * 3), 0, int(m_lines.size() - 1)));
      return true;
    case KeyEnter:
      replaceSelection("\n");
      break;
    case KeyTab:
      replaceSelection(std::string(m_language.indentation, ' '));
      break;
    case KeyHome:
      m_cursor = m_lines[current];
      break;
    case KeyEnd:
      m_cursor = m_lines[current] + line(current).size();
      break;
    case KeyUp:
    case KeyDown: {
      const auto index = size_t(util::clamp(int(current) + (event.type == KeyDown ? 1 : -1), 0, int(m_lines.size() - 1)));
      auto pos = util::min(line(index).size(), m_cursor - m_lines[current]);
      while (pos > 0 && pos < line(index).size() && (line(index)[pos] & 0xc0) == 0x80) {
        --pos;
      }

      m_cursor = m_lines[index] + pos;
      break;
    }

    default:
      return false;
    }
  }

  if (!event.shift) {
    m_anchor = m_cursor;
  }

  reveal();
  return true;
}

void ScriptEditor::paint(render::Renderer& r, const Theme& theme) {
  if (isHovered() && isEnabled() && m_popup.hovered == -1) {
    r.requestCursor(Cursor::Shape::Text);
  }

  const auto& p = theme.palette;
  m_height = r.measureText("Mg").height + 4;
  m_gutter = m_lineNumbers ? r.measureText(std::to_string(m_lines.size())).width + 24 : 8;
  const auto g = geometry();
  const auto style = styled(theme, styleType(), {p.textPrimary, p.base, p.border, theme.metrics.borderWidth, theme.metrics.cornerRadius});
  r.drawRect(g, style.background, style.border, style.radius, style.borderWidth);
  r.pushClipRect(util::rectInset(g, Margins::uniform(3)));
  float y = g.y + 5;
  for (size_t i = m_first; i < m_lines.size() && y < g.bottom(); ++i, y += m_height) {
    if (m_lineNumbers) {
      r.drawText({g.x + 8, y}, std::to_string(i + 1), isEnabled() ? p.textSecondary : style.foreground);
    }

    r.pushClipRect({g.x + m_gutter, y, util::max(0.f, g.width - m_gutter - 4), m_height});
    float x = g.x + m_gutter - m_scroll;
    const auto content = line(i);
    const auto offset = [&](size_t pos) {
      if (pos <= m_lines[i]) {
        return x;
      }

      return x + r.measureText(content.substr(0, pos - m_lines[i])).width;
    };

    const auto [first, last] = std::minmax(m_cursor, m_anchor);
    const auto left = offset(first);
    const bool newline = i + 1 < m_lines.size() && first < m_lines[i + 1] && last >= m_lines[i + 1];
    const auto right = offset(last) + (newline ? r.measureText(" ").width : 0.f);
    if (isEnabled() && right > left) {
      r.drawRectFilled({left, y, right - left, m_height}, p.systemColors ? p.accent : p.surfaceActive);
    }

    if (isEnabled() && isFocused() && i == row()) {
      r.drawRectFilled({offset(m_cursor), y, 1.5f, m_height - 2}, p.accent);
    }

    for (size_t start = 0; start < content.size();) {
      size_t end = start + 1;
      const auto ch = static_cast<unsigned char>(content[start]);
      auto color = p.textPrimary;
      if (m_language.markdown) {
        const auto span = markdownSpan(content, start, p);
        end = span.first;
        color = span.second;
      } else if (!m_language.lineComment.empty() && content.substr(start).starts_with(m_language.lineComment)) {
        end = content.size();
        color = p.textSecondary;
      } else if (m_language.quotes.contains(char(ch))) {
        color = p.success;
        while (end < content.size()) {
          char c = content[end++];
          if (c == '\\' && end < content.size()) {
            ++end;
          } else if (c == ch) {
            break;
          }
        }
      } else if (std::isalnum(ch) || ch == '_' || ch >= 128) {
        while (end < content.size()) {
          auto c = static_cast<unsigned char>(content[end]);
          if (!std::isalnum(c) && c != '_' && c < 128) {
            break;
          }

          ++end;
        }

        if (m_language.keywords.contains(content.substr(start, end - start))) {
          color = p.accent;
        } else if (std::isdigit(ch)) {
          color = p.warning;
        }
      }

      const auto token = content.substr(start, end - start);
      const bool selected = isEnabled() && p.systemColors && first != last && m_lines[i] + start < last && m_lines[i] + end > first;
      if (selected && m_lines[i] + start >= first && m_lines[i] + end <= last) {
        color = p.accentText;
      }

      r.drawText({x, y}, token, isEnabled() ? color : style.foreground);
      if (selected && (m_lines[i] + start < first || m_lines[i] + end > last)) {
        r.pushClipRect({left, y, right - left, m_height});
        r.drawText({x, y}, token, p.accentText);
        r.popClipRect();
      }

      x += r.measureText(token).width;
      start = end;
    }

    r.popClipRect();
  }

  r.popClipRect();
  if (completionVisible()) {
    paintCompletion(r, theme);
  } else {
    hideCompletion();
  }
}

void ScriptEditor::paintCompletion(render::Renderer& renderer, const Theme& theme) {
  const auto bounds = geometry().inset(Margins::uniform(3));
  const auto& entries = m_popup.result.suggestions;
  const int count = static_cast<int>(entries.size());
  const auto& colors = theme.palette;
  const auto lineHeight = renderer.measureText("Mg").height;
  const float rowHeight = util::max(24.F, lineHeight + 8);
  const float caretTop = bounds.y + 2 + (static_cast<float>(row() - m_first) * m_height);
  const float caretBottom = caretTop + m_height;
  const auto below = bounds.bottom() - caretBottom;
  const auto above = caretTop - bounds.y;
  const bool flip = above > below && below < rowHeight * static_cast<float>(util::min(6, count) + 1);
  const auto available = util::max(above, below);
  const int capacity = util::max(1, static_cast<int>(available / rowHeight));
  const int hint = capacity > 1 ? 1 : 0;
  m_popup.rows = util::min(util::min(capacity - hint, 6), count);
  m_popup.rowHeight = rowHeight;
  m_popup.first = util::clamp(m_popup.first, util::max(0, m_popup.current - m_popup.rows + 1), util::min(m_popup.current, count - m_popup.rows));

  const float width = util::min(bounds.width, 460.F);
  const float height = rowHeight * static_cast<float>(m_popup.rows + hint);
  const float anchor = bounds.x + m_gutter - m_scroll + renderer.measureText(line(row()).substr(0, m_popup.result.begin - m_lines.at(row()))).width;
  const float left = util::clamp(anchor, bounds.x, bounds.right() - width);
  const float top = util::clamp(flip ? caretTop - height : caretBottom, bounds.y, util::max(bounds.y, bounds.bottom() - height));
  m_popup.bounds = {.x = left, .y = top, .width = width, .height = height};
  renderer.pushClipRect(bounds);
  renderer.drawRect(m_popup.bounds, colors.surface, colors.border, theme.metrics.cornerRadius, theme.metrics.borderWidth);
  for (int index = 0; index < m_popup.rows; ++index) {
    const auto item = m_popup.first + index;
    const auto& entry = entries.at(static_cast<std::size_t>(item));
    const Rect rowBounds{.x = left + 1, .y = top + (static_cast<float>(index) * rowHeight) + 1, .width = util::max(0.F, width - 2), .height = rowHeight - 2};
    const bool hover = item == m_popup.hovered;
    const bool selected = item == m_popup.current;
    if (hover && item == m_popup.pressed) {
      renderer.drawRectFilled(rowBounds, colors.accentHover);
    } else if (selected || hover) {
      renderer.drawRectFilled(rowBounds, selected ? colors.accent : colors.surfaceHover);
    }

    const auto selectedInk = selected || (hover && item == m_popup.pressed);
    const auto textTop = rowBounds.y + ((rowBounds.height - lineHeight) / 2);
    const auto split = util::max(rowBounds.x + (rowBounds.width * .6F), rowBounds.right() - 10 - renderer.measureText(entry.type).width);
    renderer.pushClipRect({.x = rowBounds.x, .y = rowBounds.y, .width = util::max(0.F, split - rowBounds.x - 4), .height = rowBounds.height});
    renderer.drawText({.x = rowBounds.x + 8, .y = textTop}, entry.name, selectedInk ? colors.accentText : colors.textPrimary);
    renderer.popClipRect();
    renderer.pushClipRect(rowBounds);
    renderer.drawText({.x = split, .y = textTop}, entry.type, selectedInk ? colors.accentText : colors.textSecondary);
    renderer.popClipRect();
  }

  if (hint != 0) {
    const auto& selected = entries.at(static_cast<std::size_t>(m_popup.current));
    const auto& description = selected.declaration.empty() ? m_popup.result.type : selected.declaration;
    const float textTop = top + (static_cast<float>(m_popup.rows) * rowHeight) + ((rowHeight - lineHeight) / 2);
    renderer.pushClipRect(m_popup.bounds);
    renderer.drawText({.x = left + 8, .y = textTop}, description, colors.textSecondary);
    renderer.popClipRect();
  }

  renderer.popClipRect();
}
} // namespace glacier
