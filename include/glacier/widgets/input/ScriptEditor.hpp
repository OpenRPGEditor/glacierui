#pragma once

#include "glacier/core/Types.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include <cstddef>
#include <filesystem>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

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

// Identifiers and declarations are language data. The editor only handles
// their display, navigation and replacement in the current UTF-8 document.
struct ScriptCompletion {
  std::string name;
  std::string type;
  std::string declaration;
};

struct ScriptResolution {
  // Byte offsets of the entire identifier, including any suffix after the caret.
  std::size_t begin{};
  std::size_t end{};
  std::string type;
  std::vector<ScriptCompletion> suggestions;
  // Member access can usefully offer suggestions before the user types a prefix.
  bool member{};
};

using ScriptTypeResolver = std::function<ScriptResolution(std::string_view source, std::size_t cursor)>;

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

  void setLanguage(LanguageDefinition language);
  // A resolver is specific to a language. Set it after selecting the language.
  void setTypeResolver(ScriptTypeResolver resolver);
  [[nodiscard]] ScriptResolution resolveAt(std::size_t position) const;
  bool requestCompletion();
  [[nodiscard]] bool completionVisible() const;

  [[nodiscard]] const ScriptResolution& completion() const {
    return m_popup.result;
  }

  void hideCompletion() noexcept;

  [[nodiscard]] const LanguageDefinition& language() const {
    return m_language;
  }

  void setText(std::string text);

  [[nodiscard]] std::string_view text() const {
    return m_text;
  }

  void selectAll();

  void deselect() noexcept {
    hideCompletion();
    m_anchor = m_cursor;
  }

  [[nodiscard]] bool hasSelectedText() const noexcept {
    return m_anchor != m_cursor;
  }

  [[nodiscard]] std::string_view selectedText() const noexcept;

  [[nodiscard]] std::size_t cursorPosition() const {
    return m_cursor;
  }

  [[nodiscard]] std::size_t cursorLine() const {
    return row();
  }

  void goToLine(std::size_t index);
  // Diagnostic positions use one-based lines and Unicode character columns.
  void goToLocation(std::size_t number, std::size_t column = 1);
  bool handleEvent(const render::InputEvent& event);
  Signal<std::string_view> textChanged;

protected:
  void paint(render::Renderer& renderer, const Theme& theme) override;

private:
  struct Popup {
    ScriptResolution result;
    Rect bounds;
    float rowHeight{};
    int rows{};
    int first{};
    int current{};
    int hovered{-1};
    int pressed{-1};
  };

  bool showCompletion(bool automatic);
  bool completionEvent(const render::InputEvent& event);
  void acceptCompletion(int index);
  void paintCompletion(render::Renderer& renderer, const Theme& theme);
  void indexLines();
  [[nodiscard]] std::size_t row() const;
  [[nodiscard]] std::string_view line(std::size_t index) const;
  void replaceSelection(std::string_view text);
  void reveal();
  ScriptTypeResolver m_resolver;
  Popup m_popup;
  LanguageDefinition m_language;
  std::string m_text;
  std::vector<std::size_t> m_lines{0};
  std::size_t m_cursor = 0;
  std::size_t m_anchor = 0;
  std::size_t m_first = 0;
  float m_scroll = 0;
  float m_height = 22;
  float m_gutter = 48;
  bool m_lineNumbers = true;
};
} // namespace glacier
