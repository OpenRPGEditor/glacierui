#include "glacier/core/DiagnosticBag.hpp"
#include "glacier/core/Font.hpp"
#include "glacier/core/StyleSheet.hpp"
#include "glacier/core/TextShaper.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/containers/Viewport.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/input/ComboBox.hpp"
#include "glacier/widgets/input/Dial.hpp"
#include "glacier/widgets/input/DoubleSpinBox.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/ScriptEditor.hpp"
#include "glacier/widgets/input/SpinBox.hpp"
#include <cstdint>
#include <vector>
#if GLACIER_WITH_SDL3 && !defined(_WIN32)
#include <SDL3/SDL_init.h>
#endif
#include <array>
#include <cstdlib>
#include <print>
#include <source_location>
#include <string>
#include <string_view>
#include <type_traits>

namespace {
using enum glacier::render::InputEventType;

bool check(bool passed = true, std::source_location where = std::source_location::current()) {
  static bool success = true;
  if (!passed) {
    std::println("Field interaction failed at {} on line {}", where.function_name(), where.line());
    success = false;
  }

  return success;
}

template <class Control>
void disabledField() {
  Control field;
  const auto theme = glacier::Theme::glacier();
  const auto defaults = glacier::ControlStyle{.foreground = theme.palette.textPrimary, .background = theme.palette.base, .border = theme.palette.border};
  field.setEnabled(false);
  const auto style = field.styled(theme, field.styleType(), defaults);
  check(style.foreground == theme.palette.textDisabled);
  check(style.background != defaults.background && style.border != defaults.border);
  check(field.setStyleSheet(std::string(field.styleType()) + ":disabled { color: #123456; background-color: #112233; border-color: #324152; }"));
  const auto custom = field.styled(theme, field.styleType(), defaults);
  check(custom.background == glacier::Color::fromHex(0x112233) && custom.border == glacier::Color::fromHex(0x324152) && custom.foreground == glacier::Color::fromHex(0x123456));
}

void focusedHistory() {
  glacier::JsonLayout form;
  glacier::DiagnosticBag diagnostics(glacier::DiagnosticBag::Sink{});
  check(form.load(R"({"type":"VBox","children":[{"type":"LineEdit","id":"name","text":"Alex"},{"type":"LineEdit","id":"note"}]})", diagnostics));
  auto* name = dynamic_cast<glacier::LineEdit*>(form.widget("name"));
  const auto* note = dynamic_cast<glacier::LineEdit*>(form.widget("note"));
  if (name == nullptr || note == nullptr) {
    check(false);
    return;
  }

  check(!form.handleEvent({.type = KeyUndo}));
  check(form.handleEvent({.type = KeyTab}) && name->isFocused());
  check(form.handleEvent({.type = KeySelectAll}));
  check(form.handleEvent({.type = TextInput, .text = "Lee"}));
  check(form.handleEvent({.type = KeyTab}) && note->isFocused());
  check(form.handleEvent({.type = TextInput, .text = "Gate"}));
  check(form.handleEvent({.type = KeyUndo}) && note->text().empty() && name->text() == "Lee");
  check(form.handleEvent({.type = KeyTab, .shift = true}) && name->isFocused());
  check(form.handleEvent({.type = KeyUndo}) && name->selectedText() == "Alex");
  check(form.handleEvent({.type = KeyRedo}) && name->text() == "Lee" && note->text().empty());
  name->setReadOnly(true);
  check(!form.handleEvent({.type = KeyUndo}) && name->text() == "Lee");
  check(form.handleEvent({.type = KeyTab}) && note->isFocused());
  check(form.handleEvent({.type = KeyRedo}) && note->text() == "Gate");
}

void lineHistory() {
  glacier::LineEdit field("17");
  field.setFocused(true);
  field.selectAll();
  int changes = 0;
  field.textChanged.connect([&](std::string_view) {
    ++changes;
  });
  check(field.handleEvent({.type = TextInput, .text = "23"}));
  check(field.handleEvent({.type = KeyUndo}) && field.text() == "17" && field.selectedText() == "17");
  check(field.handleEvent({.type = KeyRedo}) && field.text() == "23" && !field.hasSelectedText());
  check(changes == 3);

  field.setText("A界x");
  check(field.handleEvent({.type = KeyLeft}));
  check(field.handleEvent({.type = KeyBackspace}) && field.text() == "Ax");
  check(field.handleEvent({.type = KeyUndo}) && field.text() == "A界x");
  check(field.cursorPosition() == 4 && !field.hasSelectedText());
  check(field.handleEvent({.type = TextInput, .text = "B"}) && field.text() == "A界Bx");
  check(field.handleEvent({.type = KeyRedo}) && field.text() == "A界Bx");
  field.setReadOnly(true);
  check(!field.handleEvent({.type = KeyUndo}) && field.text() == "A界Bx" && !field.canUndo());
  field.setReadOnly(false);
  check(field.canUndo() && !field.canRedo());
  field.clearHistory();
  check(!field.canUndo() && !field.canRedo() && field.text() == "A界Bx");
  check(field.handleEvent({.type = KeyDelete}) && field.text() == "A界B");
  field.setText("another record");
  check(field.handleEvent({.type = KeyUndo}) && field.text() == "another record");

  // A validator can replace the text synchronously during undo.
  field.selectAll();
  check(field.handleEvent({.type = TextInput, .text = "draft"}));
  field.textChanged.connect([&](std::string_view text) {
    if (text == "another record") {
      field.setText("validated");
    }
  });
  field.undo();
  check(field.text() == "validated" && !field.canUndo() && !field.canRedo());
}

template <class Control>
void textField() {
  Control field;
  field.setGeometry({.x = 0, .y = 0, .width = 300, .height = 40});
  field.setFocused(true);
  check(field.handleEvent({.type = TextInput, .text = "A界x"}));
  check(field.handleEvent({.type = KeyEnd}));
  check(field.handleEvent({.type = KeyLeft, .shift = true}));
  check(field.selectedText() == "x");
  check(field.handleEvent({.type = TextInput, .text = "B"}) && field.text() == "A界B");
  check(field.handleEvent({.type = KeyHome}));
  check(field.handleEvent({.type = KeyRight}));
  check(field.handleEvent({.type = KeyDelete}) && field.text() == "AB");
  check(field.handleEvent({.type = KeySelectAll}) && field.selectedText() == "AB");
#if GLACIER_WITH_SDL3 && !defined(_WIN32)
  check(field.handleEvent({.type = KeyCut}) && field.text().empty());
  check(field.handleEvent({.type = KeyPaste}) && field.text() == "AB");
#endif
  field.setEnabled(false);
  field.handleEvent({.type = TextInput, .text = "unexpected"});
  check(field.text() == "AB");
}

template <class Numeric>
void numericField() {
  Numeric field(-50, 50, 1);
  field.setGeometry({.x = 0, .y = 0, .width = 200, .height = 40});
  glacier::FocusChain focus(field);
  check(focus.handleEvent({.type = KeyTab}));
  check(!field.hasPendingChange());
  check(focus.handleEvent({.type = TextInput, .text = "01"}));
  check(!field.hasPendingChange());
  check(focus.handleEvent({.type = KeySelectAll}));
  check(focus.handleEvent({.type = TextInput, .text = "-24"}));
  check(field.hasPendingChange() && field.previewValue() == -24 && field.value() == 1);
  check(focus.handleEvent({.type = KeyEnter}) && field.value() == -24);
  check(!field.hasPendingChange());
  for (const std::string& text : std::array<std::string, 6>{"--", "abc", "42a", "1e10000", "51", "-53"}) {
    check(focus.handleEvent({.type = TextInput, .text = text}));
    check(!field.hasPendingChange() && field.previewValue() == -24);
    check(focus.handleEvent({.type = KeyEnter}) && field.value() == -24);
  }
  check(focus.handleEvent({.type = TextInput, .text = "2.5"}));
  check(field.hasPendingChange() == std::is_same_v<Numeric, glacier::DoubleSpinBox>);
  check(focus.handleEvent({.type = KeyTab}));
  if constexpr (std::is_same_v<Numeric, glacier::DoubleSpinBox>) {
    check(field.value() == 2.5);
  } else {
    check(field.value() == -24);
  }

  check(focus.handleEvent({.type = TextInput, .text = "31"}));
  check(focus.handleEvent({.type = KeyLeft}));
  check(focus.handleEvent({.type = KeyDelete}));
  check(focus.handleEvent({.type = KeyEnter}) && field.value() == 3);
  check(focus.handleEvent({.type = TextInput, .text = "22"}));
  check(field.hasPendingChange() && field.previewValue() == 22);
  auto* editor = field.activeEditor();
  check(editor != nullptr && editor->canUndo() && !editor->canRedo());
  editor->undo();
  check(!field.hasPendingChange() && field.value() == 3 && editor->canRedo());
  editor->redo();
  check(field.previewValue() == 22 && field.value() == 3);
  check(focus.handleEvent({.type = KeyEscape}) && field.value() == 3 && field.previewValue() == 3 && !field.hasPendingChange());
  check(field.activeEditor() == nullptr);
  check(focus.handleEvent({.type = MouseDown, .x = 12, .y = 12, .button = 1}));
  focus.handleEvent({.type = MouseUp, .x = 12, .y = 12, .button = 1});
  check(focus.handleEvent({.type = KeySelectAll}));
  check(focus.handleEvent({.type = TextInput, .text = "18"}));
  focus.handleEvent({.type = FocusLost});
  check(field.value() == 18 && field.activeEditor() == nullptr);
  field.setEnabled(false);
  check(!focus.handleEvent({.type = TextInput, .text = "2"}));
}

void viewportEdit() {
  glacier::render::Renderer renderer({.backend = glacier::render::BackendType::Null});
  const auto theme = glacier::Theme::dark();
  glacier::Viewport viewport;
  viewport.setGeometry({.x = 10, .y = 10, .width = 150, .height = 32});
  auto* field = viewport.emplaceChild<glacier::SpinBox>();
  field->setGeometry({.x = 12, .y = 12, .width = 240, .height = 30});
  glacier::FocusChain focus(viewport);
  check(focus.handleEvent({.type = KeyTab}));
  check(focus.handleEvent({.type = TextInput, .text = "24"}));
  renderer.beginFrame(theme);
  const auto clip = renderer.currentClipRect();
  viewport.render(renderer, theme);
  check(renderer.currentClipRect() == clip);
  renderer.endFrame(false);
  check(focus.handleEvent({.type = KeyEnter}) && field->value() == 24);
}

void comboEdit() {
  glacier::ComboBox combo;
  combo.setItems({"Map", "Event"});
  combo.setGeometry({.x = 0, .y = 0, .width = 240, .height = 32});
  glacier::FocusChain focus(combo);
  check(focus.handleEvent({.type = KeyTab}));
  check(!focus.handleEvent({.type = TextInput, .text = "inert"}));
  combo.setEditable(true);
  check(focus.handleEvent({.type = KeySelectAll}));
  check(focus.handleEvent({.type = TextInput, .text = "Event"}));
  check(focus.handleEvent({.type = KeyEnter}) && combo.currentIndex() == 1);
  check(focus.handleEvent({.type = TextInput, .text = "Custom"}));
  check(focus.handleEvent({.type = KeyTab}) && combo.currentText() == "Custom" && combo.currentIndex() == -1);
  check(focus.handleEvent({.type = TextInput, .text = "Cancel"}));
  check(focus.handleEvent({.type = KeyEscape}) && combo.currentText() == "Custom");
  combo.editTextChanged.connect([&combo](std::string_view) {
    combo.setItems({"Map", "Event"});
  });
  check(focus.handleEvent({.type = TextInput, .text = "reset"}));
  check(combo.currentText() == "Map");
  combo.setEditable(false);
  check(combo.currentIndex() == 0 && combo.currentText() == "Map");
}

void twoWay() {
  glacier::JsonLayout form;
  glacier::DiagnosticBag diagnostics(glacier::DiagnosticBag::Sink{});
  check(form.load(
      R"({"type":"VBox","children":[{"type":"SpinBox","id":"quantity"},{"type":"Dial","id":"knob"}],"connections":[["quantity","valueChanged","knob","setValue"],["knob","valueChanged","quantity","setValue"]]})",
      diagnostics));
  auto* spin = dynamic_cast<glacier::SpinBox*>(form.widget("quantity"));
  auto* dial = dynamic_cast<glacier::Dial*>(form.widget("knob"));
  if (spin == nullptr || dial == nullptr) {
    check(false);
    return;
  }

  spin->setFocused(true);
  check(form.handleEvent({.type = TextInput, .text = "17"}));
  check(form.handleEvent({.type = KeyEnter}));
  check(spin->value() == 17 && dial->value() == 17);
  check(form.handleEvent({.type = TextInput, .text = "5"}));
  check(form.handleEvent({.type = KeyEscape}));
  check(spin->value() == 17 && dial->value() == 17);

  dial->setValue(28);
  check(spin->value() == 28);
}

void directions() {
  using glacier::TextDirection;
  using glacier::TextScript;
  using glacier::TextShaper;
  check(TextShaper::detectDirection("١٢٣ A") == TextDirection::LeftToRight);
  check(TextShaper::detectDirection("١٢٣") == TextDirection::LeftToRight);
  check(TextShaper::detectDirection("١٢٣", TextDirection::Auto) == TextDirection::Auto);
  check(TextShaper::detectDirection("... אבג") == TextDirection::RightToLeft);
  check(TextShaper::detectDirection("Б אבג") == TextDirection::LeftToRight);
  check(TextShaper::detectDirection("\u2067אבג\u2069 English") == TextDirection::LeftToRight);
  check(TextShaper::detectScript("שלום") == TextScript::Hebrew);
  check(TextShaper::detectScript("مرحبا") == TextScript::Arabic);

  const auto& fonts = glacier::FontManager::current();
  check(fonts.shape("Plain text").embeddings.empty());
  check(fonts.shape("שלום").embeddings.empty());
  for (const char* const text : {"א 12 ב", "ب AB ت", "ب 12 ت"}) {
    const auto run = fonts.shape(text);
    check(run.direction == TextDirection::RightToLeft);
    std::vector<std::uint32_t> offsets;
    for (const auto& glyph : run.glyphs) {
      if (offsets.empty() || offsets.back() != glyph.cluster) {
        offsets.push_back(glyph.cluster);
      }
    }

    check(offsets == std::vector<std::uint32_t>{6, 5, 3, 4, 2, 0});
    if (run.embeddings.size() != 2) {
      check(false);
      continue;
    }

    check(run.embeddings.front().cluster == 3 && run.embeddings.front().level == 2);
    check(run.embeddings.back().cluster == 5 && run.embeddings.back().level == 1);
  }
}

} // namespace

int main() {
  directions();
  disabledField<glacier::SpinBox>();
  disabledField<glacier::DoubleSpinBox>();
  disabledField<glacier::LineEdit>();
  disabledField<glacier::ScriptEditor>();
  disabledField<glacier::ComboBox>();

#if GLACIER_WITH_SDL3 && !defined(_WIN32)
  check(SDL_Init(SDL_INIT_VIDEO));
#endif
  focusedHistory();
  lineHistory();
  textField<glacier::LineEdit>();
  textField<glacier::ScriptEditor>();
  numericField<glacier::SpinBox>();
  numericField<glacier::DoubleSpinBox>();
  viewportEdit();
  comboEdit();
  twoWay();
#if GLACIER_WITH_SDL3 && !defined(_WIN32)
  SDL_Quit();
#endif
  return check() ? EXIT_SUCCESS : EXIT_FAILURE;
}
