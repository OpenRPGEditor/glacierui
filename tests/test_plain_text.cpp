#include "glacier/core/ClipboardManager.hpp"
#include "glacier/core/Font.hpp"
#include "glacier/core/LayoutDirection.hpp"
#include "glacier/core/TextShaper.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/display/MultiLineLabel.hpp"
#include "glacier/widgets/input/TextEdit.hpp"
#include "widgets/input/PlainTextLayoutPriv.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <print>
#include <source_location>
#include <string>
#include <vector>
#if GLACIER_WITH_SDL3 && !defined(_WIN32)
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_video.h>
#endif

namespace {
namespace render = glacier::render;
using enum render::InputEventType;

void check(bool passed, std::source_location where = std::source_location::current()) {
  if (!passed) {
    std::println("Multiline interaction failed at {} on line {}", where.function_name(), where.line());
    std::quick_exit(EXIT_FAILURE);
  }
}

struct Cluster {
  std::uint32_t offset;
  float width{};
};

std::vector<Cluster> visualClusters(const glacier::ShapedRun& run) {
  // A single Arabic letter may have separate glyphs for its base and dots.
  std::vector<Cluster> clusters;
  for (const auto& glyph : run.glyphs) {
    if (clusters.empty() || clusters.back().offset != glyph.cluster) {
      clusters.push_back({.offset = glyph.cluster});
    }

    clusters.back().width += glyph.xAdvance;
  }

  return clusters;
}

void directions() {
  auto const& fonts = glacier::FontManager::current();
  const std::string lines = "Latin\nالعربية";
  glacier::detail::PlainTextLayout rows(lines);
  check(rows.preferredLineHeight() >= fonts.measureText("العربية").height + 3);
  rows.format({.x = 0, .y = 0, .width = 360, .height = 160}, false, true, false);
  check(rows.count() == 2);
  check(rows.height() >= fonts.measureText("العربية").height + 3);
  check(rows.row(0).ascent == fonts.shape("Latin").ascent);
  check(rows.row(1).ascent == fonts.shape("العربية").ascent);
}

void visualEditing(auto& edit) {
  edit.setGeometry({0, 0, 400, 88});
  edit.setLayoutDirection(glacier::LayoutDirection::RightToLeft);
  edit.setFocused(true);
  edit.setText("אבג");
  check(edit.handleEvent({.type = KeyHome}) && edit.cursorPosition() == 0);
  check(edit.handleEvent({.type = KeyLeft}) && edit.cursorPosition() == 2);
  check(edit.handleEvent({.type = KeyLeft, .shift = true}) && edit.selectedText() == "ב");
  check(edit.handleEvent({.type = KeyRight}) && edit.cursorPosition() == 2 && !edit.hasSelectedText());
  edit.selectAll();
  check(edit.handleEvent({.type = KeyLeft}) && edit.cursorPosition() == edit.text().size());
  edit.selectAll();
  check(edit.handleEvent({.type = KeyRight}) && edit.cursorPosition() == 0);
  check(edit.handleEvent({.type = KeyDelete}) && edit.text() == "בג");

  edit.setText("بِت");
  check(edit.handleEvent({.type = KeyHome}));
  check(edit.handleEvent({.type = KeyLeft}) && edit.cursorPosition() == 4);
  check(edit.handleEvent({.type = KeyBackspace}) && edit.text() == "ت");
  edit.setText("١٢٣");
  check(edit.handleEvent({.type = KeyHome}));
  check(edit.handleEvent({.type = KeyRight}) && edit.cursorPosition() == 2);

  for (const char* const text : {"א 1234 ב", "ب ABCD ت"}) {
    edit.setText(text);
    check(edit.handleEvent({.type = KeyHome}));
    for (size_t const offset : {2U, 3U, 6U, 5U, 4U, 7U, 8U, 10U}) {
      check(edit.handleEvent({.type = KeyLeft}) && edit.cursorPosition() == offset);
    }

    for (size_t const offset : {8U, 7U, 4U, 5U, 6U, 3U, 2U, 0U}) {
      check(edit.handleEvent({.type = KeyRight}) && edit.cursorPosition() == offset);
    }
  }

  edit.setText("ب 12 ت");
  check(edit.handleEvent({.type = KeyHome}));
  check(edit.handleEvent({.type = KeyLeft}));
  check(edit.handleEvent({.type = KeyLeft}));
  check(edit.handleEvent({.type = KeyLeft, .shift = true}) && edit.selectedText() == "2");
  check(edit.handleEvent({.type = KeyLeft, .shift = true}) && edit.selectedText() == "12");
  const auto run = glacier::FontManager::current().shape(edit.text());
  const auto clusters = visualClusters(run);
  check(clusters.size() == 6 && clusters.at(2).width > 0);
  const float left = 392 - run.totalAdvance + clusters.at(0).width + clusters.at(1).width;
  const float width = clusters.at(2).width;
  check(edit.handleEvent({.type = MouseDown, .x = left + (width * .1f), .y = 12, .button = 1}));
  check(edit.cursorPosition() == 3 && !edit.hasSelectedText());
  check(edit.handleEvent({.type = MouseMove, .x = left + (width * .9f), .y = 12, .leftButtonHeld = true}));
  check(edit.handleEvent({.type = MouseUp, .x = left + (width * .9f), .y = 12, .button = 1}));
  check(edit.selectedText() == "1");
  check(edit.handleEvent({.type = KeyLeft}) && edit.cursorPosition() == 3);
  check(edit.handleEvent({.type = KeyRight}) && edit.cursorPosition() == 4);
  check(edit.handleEvent({.type = KeyRight, .shift = true}) && edit.selectedText() == "2");
  check(edit.handleEvent({.type = MouseDown, .x = left + (width * .9f), .y = 12, .button = 1, .clicks = 2}));
  check(edit.selectedText() == "12");
  check(edit.handleEvent({.type = MouseDown, .x = 398, .y = 12, .button = 1}));
  check(edit.cursorPosition() == 0);
  check(edit.handleEvent({.type = MouseUp, .x = 2, .y = 12, .button = 1}));
  check(edit.selectedText() == edit.text());
}

void visualLayout() {
  using glacier::detail::PlainTextLayout;
  const glacier::Rect bounds{.x = 10, .y = 20, .width = 300, .height = 100};
  std::string text;
  PlainTextLayout layout(text);
  layout.format(bounds, false, false, true);
  check(layout.column({}) == bounds.right());
  layout.format(bounds, false, false, false);
  check(layout.column({}) == bounds.x);
  text = "123";
  layout.invalidate();
  layout.format(bounds, false, false, true);
  check(layout.column({}) < layout.column({.offset = text.size()}));
  check(std::abs(layout.column({.offset = text.size()}) - bounds.right()) < .01f);

  text = "ب 12 ت";
  layout.invalidate();
  layout.format(bounds, false, false, false);
  check(std::abs(layout.column({}) - bounds.right()) < .01f);
  const auto advance = layout.width();
  const glacier::Rect resized{.x = 20, .y = 10, .width = 204, .height = 42};
  layout.format(resized, false, false, false);
  check(layout.width() == advance && layout.bounds() == resized);
  check(std::abs(layout.column({}) - resized.right()) < .01F);
  layout.format(bounds, false, false, false);
  const auto first = layout.column({.offset = 5});
  const auto last = layout.column({.offset = 3});
  check(first < last);
  const auto hit = layout.hit({.x = first + .1f, .y = 22});
  check(hit.offset == 3 && std::abs(layout.column(hit) - first) < .01f);
  check(std::abs(layout.column(layout.at(0, last)) - last) < .01f);

  render::Renderer renderer({.backend = render::BackendType::Null});
  check(renderer.isValid());
  const auto theme = glacier::Theme::dark();
  renderer.beginFrame(theme);
  layout.paint(renderer, theme, theme.palette.textPrimary, hit, 4, false);
  float left = bounds.right();
  float right = bounds.x;
  for (const auto& vertex : renderer.drawList().vertices) {
    if (vertex.colorABGR == theme.palette.accent.toABGR32()) {
      left = std::min(left, vertex.position.x);
      right = glacier::util::max(right, vertex.position.x);
    }
  }

  check(std::abs(left - first) < 1.F && std::abs(right - layout.column({.offset = 4})) < 1.F);
  renderer.endFrame(false);

  text = "אבג 1234";
  layout.invalidate();
  const float width = glacier::util::max(glacier::measureDefaultText("אבג ").width, glacier::measureDefaultText("1234").width) + 1;
  layout.format({.x = 0, .y = 0, .width = width, .height = 100}, true, false, false);
  check(layout.count() == 2);
  check(layout.row(1).rtl && layout.row(1).alignRight);
  check(layout.lineAt({.offset = layout.row(0).end, .previousRow = true}) == 0);
  check(layout.lineAt({.offset = layout.row(1).start}) == 1);

  text = "אבג\nדהו\nזחט\nיכל\nמנס";
  layout.invalidate();
  layout.format({.x = 10, .y = 20, .width = 150, .height = 30}, true, true, true);
  check(layout.bounds().x > 10 && layout.bounds().right() == 160);
  layout.format({.x = 22, .y = 20, .width = 150, .height = 30}, true, true, true);
  check(layout.bounds().x > 22 && layout.bounds().right() == 172);
}

void editing() {
  glacier::TextEdit edit;
  edit.setGeometry({.x = 0, .y = 0, .width = 220, .height = 120});
  check(edit.tabStop() == true);
  check(!edit.isReadOnly() && edit.wordWrap());
  check(!edit.handleEvent({.type = TextInput, .text = "ignored"}));
  edit.setFocused(true);
  int changes = 0;
  edit.textChanged.connect([&](std::string_view value) {
    check(edit.text() == value);
    ++changes;
  });

  edit.setText("first\r\nsecond\n");
  edit.setText("first\r\nsecond\n");
  check(changes == 1 && edit.lineCount() == 3);
  check(edit.handleEvent({.type = KeyEnd}) && edit.cursorPosition() == 5);
  check(edit.handleEvent({.type = KeyRight}) && edit.cursorPosition() == 7);
  check(edit.handleEvent({.type = KeyBackspace}) && edit.text() == "firstsecond\n");
  check(edit.canUndo() && changes == 2);
  check(edit.handleEvent({.type = KeyUndo}) && edit.cursorPosition() == 7);
  check(edit.text() == "first\r\nsecond\n" && edit.canRedo());
  check(edit.handleEvent({.type = KeyRedo}) && edit.text() == "firstsecond\n");
  edit.undo();
  check(edit.handleEvent({.type = KeyEnd, .shift = true}) && edit.selectedText() == "second");
  check(edit.handleEvent({.type = TextInput, .text = "世界"}) && edit.text() == "first\r\n世界\n");
  check(!edit.canRedo());
  edit.undo();
  check(edit.selectedText() == "second");
  edit.redo();
  check(!edit.hasSelectedText());
  check(edit.handleEvent({.type = KeyEnter}) && edit.text() == "first\r\n世界\n\n");
  check(edit.cursorLine() == 2 && edit.lineCount() == 4);
  check(edit.handleEvent({.type = KeyDown}) && edit.cursorLine() == 3);
  check(edit.handleEvent({.type = KeyHome, .control = true}) && edit.cursorPosition() == 0);
  check(!edit.handleEvent({.type = KeyTab}));

  edit.setReadOnly(true);
  check(edit.isReadOnly() && !edit.canUndo());
  const auto count = changes;
  check(edit.handleEvent({.type = KeySelectAll}) && edit.selectedText() == edit.text());
  for (const auto key : {KeyCut, KeyPaste, KeyBackspace, KeyDelete, KeyEnter, TextInput, KeyUndo, KeyRedo}) {
    edit.handleEvent({.type = key, .text = "ignored"});
  }

  check(edit.text() == "first\r\n世界\n\n" && changes == count);
  edit.setReadOnly(false);
  check(edit.handleEvent({.type = KeyDelete}) && edit.text().empty());
  check(changes == count + 1);
  check(edit.handleEvent({.type = KeyBackspace}) && changes == count + 1);
  edit.setText("replacement");
  check(!edit.canUndo() && !edit.canRedo() && !edit.hasSelectedText());
  edit.handleEvent({.type = FocusLost});
  check(!edit.isFocused() && !edit.handleEvent({.type = KeySelectAll}));
}

void recordHistory() {
  glacier::TextEdit edit;
  edit.setFocused(true);
  check(edit.handleEvent({.type = TextInput, .text = "same"}));
  check(edit.handleEvent({.type = KeyEnter}));
  edit.undo();
  edit.setText("same");
  check(edit.canUndo() && edit.canRedo());
  edit.selectAll();
  const auto caret = edit.cursorPosition();
  int changes = 0;
  edit.textChanged.connect([&](std::string_view) {
    ++changes;
  });
  edit.clearHistory();
  check(!edit.canUndo() && !edit.canRedo());
  edit.undo();
  edit.redo();
  check(edit.text() == "same" && edit.selectedText() == "same" && edit.cursorPosition() == caret && changes == 0);
  check(edit.handleEvent({.type = TextInput, .text = "new"}) && edit.canUndo());
  edit.undo();
  check(edit.text() == "same" && !edit.canUndo() && changes == 2);
}

void graphemes() {
  glacier::TextEdit edit;
  edit.setGeometry({.x = 0, .y = 0, .width = 320, .height = 120});
  edit.setFocused(true);
  const std::string accent = "e\u0301";
  const std::string emoji = "👩🏽‍💻";
  const std::string flag = "🇨🇦";
  edit.setText(accent + emoji + flag);
  edit.setCursorPosition(1);
  check(edit.cursorPosition() == 0);
  check(edit.handleEvent({.type = KeyRight}) && edit.cursorPosition() == accent.size());
  check(edit.handleEvent({.type = KeyRight, .shift = true}) && edit.selectedText() == emoji);
  check(edit.handleEvent({.type = KeyLeft}) && !edit.hasSelectedText());
  check(edit.handleEvent({.type = KeyDelete}) && edit.text() == accent + flag);
  check(edit.handleEvent({.type = KeyEnd}));
  check(edit.handleEvent({.type = KeyBackspace}) && edit.text() == accent);
  check(edit.handleEvent({.type = KeyBackspace}) && edit.text().empty());
  edit.setText("office");
  edit.setCursorPosition(2);
  check(edit.cursorPosition() == 2);
  check(edit.handleEvent({.type = KeyRight}) && edit.cursorPosition() == 3);

  edit.setText(emoji + emoji);
  edit.setGeometry({.x = 0, .y = 0, .width = 18, .height = 120});
  check(edit.lineCount() == 2);
  check(edit.handleEvent({.type = KeyEnd}) && edit.cursorPosition() == emoji.size() && edit.cursorLine() == 0);
  check(edit.handleEvent({.type = KeyDown}) && edit.cursorLine() == 1);
  edit.setWordWrap(false);
  check(!edit.wordWrap() && edit.lineCount() == 1);
}

void pointer() {
  glacier::TextEdit edit("first word\nsecond");
  edit.setGeometry({.x = 20, .y = 30, .width = 260, .height = 130});
  const auto rowHeight = std::ceil(glacier::measureDefaultText("Mg").height) + 3;
  check(edit.handleEvent({.type = MouseDown, .x = 28, .y = 38, .button = 1}));
  check(edit.isFocused() && edit.cursorPosition() == 0);
  check(edit.handleEvent({.type = MouseMove, .x = 260, .y = 38 + rowHeight, .leftButtonHeld = true}));
  check(edit.handleEvent({.type = MouseUp, .x = 260, .y = 38 + rowHeight, .button = 1}));
  check(edit.selectedText() == edit.text());
  check(edit.handleEvent({.type = MouseDown, .x = 29, .y = 38, .button = 1, .clicks = 2}));
  check(edit.selectedText() == "first");
  check(edit.handleEvent({.type = MouseDown, .x = 29, .y = 38, .button = 1, .clicks = 3}));
  check(edit.selectedText() == "first word");
  check(!edit.handleEvent({.type = MouseDown, .x = 10, .y = 30, .button = 1}));
  check(!edit.isFocused());
  edit.setEnabled(false);
  check(!edit.handleEvent({.type = MouseDown, .x = 29, .y = 38, .button = 1}));
}

std::string paragraphs() {
  std::string result;
  for (int line = 0; line < 20; ++line) {
    result += "Line " + std::to_string(line) + "\n";
  }

  return result;
}

void scrolling() {
  glacier::TextEdit edit(paragraphs());
  edit.setGeometry({.x = 0, .y = 0, .width = 180, .height = 70});
  check(edit.lineCount() == 21 && edit.firstVisibleLine() == 0);
  edit.handleEvent({.type = MouseMove, .x = 30, .y = 30});
  check(edit.handleEvent({.type = MouseWheel, .y = -1}) && edit.firstVisibleLine() == 3);
  check(edit.handleEvent({.type = MouseWheel, .y = 1}) && edit.firstVisibleLine() == 0);
  check(edit.handleEvent({.type = MouseDown, .x = 165, .y = 12, .button = 1}));
  check(edit.handleEvent({.type = MouseMove, .x = 165, .y = 72, .leftButtonHeld = true}));
  check(edit.handleEvent({.type = MouseUp, .x = 165, .y = 72, .button = 1}));
  check(edit.firstVisibleLine() > 10);
  edit.handleEvent({.type = MouseLeave});
  check(!edit.handleEvent({.type = MouseWheel, .y = 1}));
  edit.setCursorPosition(0);
  check(edit.firstVisibleLine() == 0);
  edit.selectAll();
  check(edit.firstVisibleLine() > 10);
  edit.setText("short");
  check(edit.firstVisibleLine() == 0);

  glacier::MultiLineLabel label("alpha beta");
  const float width = glacier::measureDefaultText("alpha ").width + 4;
  label.setGeometry({.x = 0, .y = 0, .width = width, .height = 120});
  check(label.wordWrap() && !label.isScrollable() && label.lineCount() == 2);
  const float wrapped = label.sizeHint().height;
  label.setWordWrap(false);
  check(label.lineCount() == 1 && label.sizeHint().height < wrapped);
  label.setWordWrap(true);
  label.setGeometry({.x = 0, .y = 0, .width = 280, .height = 70});
  check(label.lineCount() == 1);
  int changes = 0;
  label.textChanged.connect([&](std::string_view text) {
    check(text == label.text());
    ++changes;
  });

  label.setText(paragraphs());
  label.setText(paragraphs());
  check(changes == 1 && label.lineCount() == 21);
  check(!label.handleEvent({.type = MouseWheel, .y = -1}));
  label.setScrollable(true);
  check(label.isScrollable() && label.tabStop() == true);
  label.handleEvent({.type = MouseMove, .x = 50, .y = 35});
  check(label.handleEvent({.type = MouseWheel, .y = -1}) && label.firstVisibleLine() == 3);
  check(label.handleEvent({.type = MouseDown, .x = 50, .y = 35, .button = 1}));
  check(label.handleEvent({.type = KeyEnd}) && label.firstVisibleLine() > 10);
  check(label.handleEvent({.type = KeyHome}) && label.firstVisibleLine() == 0);
  check(!label.handleEvent({.type = TextInput, .text = "ignored"}) && label.text() == paragraphs());
  label.setScrollable(false);
  check(label.firstVisibleLine() == 0 && !label.isFocused());
}

void compactText() {
  render::Renderer renderer({.backend = render::BackendType::Null});
  const auto theme = glacier::Theme::dark();
  glacier::TextEdit edit;
  const auto line = std::ceil(glacier::measureDefaultText("Mg").height) + 3;
  check(edit.minimumSizeHint().height >= line + (2 * theme.metrics.framePaddingY));

  for (bool const hint : {false, true}) {
    edit.setText(hint ? "" : "Option");
    edit.setPlaceholderText(hint ? "Option" : "");
    for (float const height : {28.F, edit.minimumSizeHint().height, 84.F}) {
      edit.setGeometry({.x = 10, .y = 50, .width = 170, .height = height});
      renderer.beginFrame(theme);
      edit.render(renderer, theme);
      renderer.endFrame(false);
      bool text = false;
      for (const auto& draw : renderer.drawList().commands) {
        if (draw.textureHandle != renderer.drawList().commands.front().textureHandle) {
          check(draw.clipRect.height >= line - 1);
          check(draw.clipRect.y >= edit.geometry().y);
          check(draw.clipRect.bottom() <= edit.geometry().bottom());
          text = true;
        }
      }

      check(text);
    }
  }
}

void focusRouting() {
  glacier::Widget root;
  auto* label = root.emplaceChild<glacier::MultiLineLabel>();
  label->setText(paragraphs());
  label->setScrollable(true);
  label->setGeometry({.x = 0, .y = 0, .width = 180, .height = 66});
  auto* edit = root.emplaceChild<glacier::TextEdit>();
  edit->setGeometry({.x = 0, .y = 70, .width = 180, .height = 66});
  glacier::FocusChain focus(root);
  check(focus.handleEvent({.type = KeyTab}) && label->isFocused());
  check(focus.handleEvent({.type = KeyEnd}) && label->firstVisibleLine() > 0);
  check(focus.handleEvent({.type = KeyTab}) && edit->isFocused());
  check(focus.handleEvent({.type = TextInput, .text = "first"}));
  check(focus.handleEvent({.type = KeyEnter}));
  check(focus.handleEvent({.type = TextInput, .text = "second"}));
  check(focus.handleEvent({.type = KeyUndo}) && edit->text() == "first\n");
  check(focus.handleEvent({.type = KeyRedo}) && edit->text() == "first\nsecond");
  edit->setLayoutDirection(glacier::LayoutDirection::RightToLeft);
  edit->setText(paragraphs());
  check(focus.handleEvent({.type = MouseDown, .x = 13, .y = 83, .button = 1}));
  check(focus.handleEvent({.type = MouseMove, .x = 13, .y = 135, .leftButtonHeld = true}));
  check(focus.handleEvent({.type = MouseUp, .x = 13, .y = 135, .button = 1}));
  check(edit->firstVisibleLine() > 10 && !edit->hasSelectedText());
}

void drawing() {
  render::Renderer renderer({.backend = render::BackendType::Null});
  check(renderer.isValid());
  auto theme = glacier::Theme::dark();
  theme.metrics.transitionMs = 0;
  theme.palette.systemColors = true;
  glacier::TextEdit edit;
  glacier::MultiLineLabel label("MIT License\n\nLong terms that wrap across several lines.\nשלום");
  label.setScrollable(true);
  const auto paint = [&](glacier::Widget& widget) {
    widget.setGeometry({.x = 20, .y = 15, .width = 220, .height = 84});
    renderer.beginFrame(theme);
    const auto clip = renderer.currentClipRect();
    widget.render(renderer, theme);
    check(renderer.currentClipRect() == clip);
    check(!renderer.drawList().vertices.empty());
    const auto size = renderer.drawList().vertices.size();
    renderer.endFrame(false);
    return size;
  };

  const auto idle = paint(edit);
  edit.setPlaceholderText("Enter text\nAnother line");
  check(edit.placeholderText() == "Enter text\nAnother line" && paint(edit) > idle);
  edit.setText("English\nمرحبا\n日本語\n🙂");
  edit.setFocused(true);
  edit.selectAll();
  check(paint(edit) > idle);
  check(paint(label) > 0 && label.lineCount() >= 5);
}

#if GLACIER_WITH_SDL3 && !defined(_WIN32)
void clipboard() {
  check(SDL_Init(SDL_INIT_VIDEO));
  check(std::string_view(SDL_GetCurrentVideoDriver()) == "offscreen");
  glacier::TextEdit edit("first\r\n世界");
  edit.setFocused(true);
  edit.selectAll();
  check(edit.handleEvent({.type = KeyCut}) && edit.text().empty());
  check(glacier::ClipboardManager::instance().text() == "first\r\n世界");
  check(edit.handleEvent({.type = KeyPaste}) && edit.text() == "first\r\n世界");
  edit.selectAll();
  check(edit.handleEvent({.type = KeyDelete, .shift = true}) && edit.text().empty());
  check(glacier::ClipboardManager::instance().text() == "first\r\n世界");
  edit.undo();
  edit.setReadOnly(true);
  edit.selectAll();
  check(edit.handleEvent({.type = KeyCopy}) && edit.selectedText() == edit.text());
  SDL_Quit();
}
#endif
} // namespace

int main() {
  directions();
  glacier::TextEdit edit;
  visualEditing(edit);
  edit.setText("אבג\nאבג");
  check(edit.handleEvent({.type = KeyLeft}) && edit.cursorPosition() == 2);
  check(edit.handleEvent({.type = KeyDown}) && edit.cursorPosition() == 9);
  check(edit.handleEvent({.type = KeyUp}) && edit.cursorPosition() == 2);
  check(edit.handleEvent({.type = KeyLeft, .control = true}) && edit.cursorPosition() == 6);
  visualLayout();
  editing();
  recordHistory();
  graphemes();
  pointer();
  scrolling();
  compactText();
  focusRouting();
  drawing();
#if GLACIER_WITH_SDL3 && !defined(_WIN32)
  clipboard();
#endif
}
