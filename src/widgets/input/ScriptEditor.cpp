#include "glacier/widgets/input/ScriptEditor.hpp"
#include "glacier/core/Resource.hpp"
#include "glacier/util/Utilities.hpp"
#include "TextSelection.hpp"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <nlohmann/json.hpp>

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
  m_text = std::move(text);
  indexLines();
  m_first = m_cursor = m_anchor = 0;
  m_scroll = 0;
  textChanged.emit(m_text);
}

void ScriptEditor::selectAll() {
  m_anchor = 0;
  m_cursor = m_text.size();
  reveal();
}

std::string_view ScriptEditor::selectedText() const noexcept {
  return detail::selectedText(m_text, m_cursor, m_anchor);
}

void ScriptEditor::replaceSelection(std::string_view text) {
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
  m_cursor = m_anchor = m_lines[util::min(index, m_lines.size() - 1)];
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
    return false;
  }

  if (event.type == FocusLost) {
    setFocused(false);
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
    if (detail::editText(event, m_text, m_cursor, m_anchor, false, [&](std::string_view text) {
          replaceSelection(text);
        })) {
      reveal();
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
  if (isHovered() && isEnabled()) {
    r.requestCursor(Cursor::Shape::Text);
  }

  const auto& p = theme.palette;
  m_height = r.measureText("Mg").height + 4;
  m_gutter = m_lineNumbers ? r.measureText(std::to_string(m_lines.size())).width + 24 : 8;
  const auto g = geometry();
  r.drawRect(g, p.base, p.border, theme.metrics.cornerRadius, theme.metrics.borderWidth);
  r.pushClipRect(util::rectInset(g, Margins::uniform(3)));
  float y = g.y + 5;
  for (size_t i = m_first; i < m_lines.size() && y < g.bottom(); ++i, y += m_height) {
    if (m_lineNumbers) {
      r.drawText({g.x + 8, y}, std::to_string(i + 1), p.textSecondary);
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
    if (right > left) {
      r.drawRectFilled({left, y, right - left, m_height}, p.systemColors ? p.accent : p.surfaceActive);
    }

    if (isFocused() && i == row()) {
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
      const bool selected = p.systemColors && first != last && m_lines[i] + start < last && m_lines[i] + end > first;
      if (selected && m_lines[i] + start >= first && m_lines[i] + end <= last) {
        color = p.accentText;
      }

      r.drawText({x, y}, token, color);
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
}
} // namespace glacier
