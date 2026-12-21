#pragma once

#include "glacier/widgets/core/Widget.hpp"
#include <filesystem>
#include <optional>
#include <set>

namespace glacier {
struct LanguageDefinition {
  std::string name;
  std::string lineComment;
  std::string quotes = "\"'";
  std::set<std::string, std::less<>> keywords;
  unsigned indentation = 2;
  bool markdown = false;
  static std::optional<LanguageDefinition> parse(std::string_view json);
  static std::optional<LanguageDefinition> load(const std::filesystem::path& path);
};

class ScriptEditor final : public Widget {
public:
  explicit ScriptEditor(Widget* parent = nullptr);

  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "ScriptEditor";
  }

  void setLineNumbersVisible(bool visible);

  [[nodiscard]] bool lineNumbersVisible() const {
    return m_lineNumbers;
  }

  void setLanguage(LanguageDefinition language) {
    m_language = std::move(language);
  }

  [[nodiscard]] const LanguageDefinition& language() const {
    return m_language;
  }

  void setText(std::string text);

  [[nodiscard]] std::string_view text() const {
    return m_text;
  }

  void selectAll();

  void deselect() noexcept {
    m_anchor = m_cursor;
  }

  [[nodiscard]] bool hasSelectedText() const noexcept {
    return m_anchor != m_cursor;
  }

  [[nodiscard]] std::string_view selectedText() const noexcept;

  [[nodiscard]] size_t cursorPosition() const {
    return m_cursor;
  }

  [[nodiscard]] size_t cursorLine() const {
    return row();
  }

  void goToLine(size_t index);
  bool handleEvent(const render::InputEvent& event);
  Signal<std::string_view> textChanged;

protected:
  void paint(render::Renderer& renderer, const Theme& theme) override;

private:
  void indexLines();
  size_t row() const;
  std::string_view line(size_t index) const;
  void replaceSelection(std::string_view text);
  void reveal();
  LanguageDefinition m_language;
  std::string m_text;
  std::vector<size_t> m_lines{0};
  size_t m_cursor = 0;
  size_t m_anchor = 0;
  size_t m_first = 0;
  float m_scroll = 0;
  float m_height = 22;
  float m_gutter = 48;
  bool m_lineNumbers = true;
};
} // namespace glacier
