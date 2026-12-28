#include "TextFileDialogPriv.hpp"

#include "glacier/core/Theme.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/LayoutEditor.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/FileDialog.hpp"
#include "glacier/widgets/input/TextEdit.hpp"

#include <filesystem>
#include <string>
#include <system_error>
#include <utility>

namespace glacier {
namespace fs = std::filesystem;

namespace {
std::string displayName(const fs::path& path) {
  const auto bytes = path.filename().u8string();
  return {bytes.begin(), bytes.end()};
}
} // namespace

TextFileDialog::TextFileDialog(LayoutEditor& editor, render::RenderWindow* owner)
: m_editor(editor)
, m_owner(owner)
, m_action(trKey("Promote text to file…"))
, m_body(m_dialog.emplaceChild<TextEdit>()) {
  m_dialog.setOpen(false);
  m_body->setTabIndex(0);
  m_body->setWordWrap(true);
  m_action.setEnabled(false);
  m_action.triggered.connect([this](bool) {
    open();
  });
  m_picker.accepted.connect([this] {
    chosen();
  });
  m_save->clicked.connect([this] {
    save();
  });
  m_cancel->clicked.connect([this] {
    m_dialog.reject();
  });
}

void TextFileDialog::prepare(const fs::path& layout, bool enabled) {
  if (isOpen()) {
    return;
  }

  m_layout = layout;
  m_target.clear();
  m_original.clear();
  m_selection = m_editor.selectedPath();
  m_action.setEnabled(false);
  m_action.setText(tr("Promote text to file…"));

  if (!enabled || !m_editor.isValid() || m_editor.mode() != LayoutEditor::Mode::Design || m_selection.empty()) {
    return;
  }

  const bool linked = m_editor.selectedTextFromFile();
  if (linked) {
    m_action.setText(tr("Edit text file…"));
  }

  auto text = m_editor.selectedText();
  if (!text) {
    if (linked) {
      m_action.setText(tr("Edit text file… (file unavailable)"));
    }

    return;
  }

  if (layout.empty()) {
    m_action.setText(linked ? tr("Edit text file… (save layout first)") : tr("Promote text to file… (save layout first)"));
    return;
  }

  if (linked) {
    m_target = m_editor.selectedTextPath();

    if (m_target.empty()) {
      m_action.setText(tr("Edit text file… (read-only)"));
      return;
    }
  }

  m_original = std::move(*text);
  m_action.setEnabled(true);
}

void TextFileDialog::open() {
  if (isOpen() || m_editor.selectedPath() != m_selection) {
    return;
  }

  if (m_target.empty()) {
    FileDialog::Options options;
    options.mode = FileDialog::Mode::SaveFile;
    options.title = tr("Promote text to file");
    options.directory = m_layout.parent_path();
    options.fileName = m_layout.stem();

    if (options.fileName.extension() == ".ui" || options.fileName.extension() == ".widget") {
      options.fileName = options.fileName.stem();
    }

    options.fileName += ".txt";
    options.filters = {{tr("Text files"), "*.txt *.md"}, {tr("All files"), "*"}};
    m_picker.open(std::move(options), m_owner);
    m_native = m_picker.isNative();
    return;
  }

  m_dialog.setTitle(trFormat("Edit text file — {}", displayName(m_target)));
  m_body->setText(m_original);
  m_save->setText(tr("Save"));
  m_cancel->setText(tr("Cancel"));

  for (auto* button : {m_save, m_cancel}) {
    button->setPressed(false);
    button->setHovered(false);
  }

  m_footer.refresh();
  focus(m_body);
  m_dialog.setOpen(true);
}

void TextFileDialog::chosen() {
  const auto path = m_picker.selectedPath();
  std::error_code error;
  const bool exists = fs::exists(path, error);

  if (exists && fs::equivalent(path, m_layout, error)) {
    m_prompt.inform(tr("Promote text to file"), tr("Choose a different file from the layout."));
    return;
  }

  if (error) {
    m_prompt.inform(tr("Promote text to file"), error.message());
    return;
  }

  // The built-in picker requires Replace. A native provider may return an
  // existing path without confirming replacement.
  if (exists && m_native) {
    m_prompt.ask(tr("Replace text file"), trFormat("Replace the contents of {} with the selected text?", displayName(path)),
                 [this, path] {
                   promote(path, true);
                 },
                 {});
    return;
  }

  promote(path, exists);
}

void TextFileDialog::promote(const fs::path& path, bool overwrite) {
  if (m_editor.selectedPath() != m_selection || m_editor.selectedTextFromFile() || m_editor.selectedText() != m_original) {
    m_prompt.inform(tr("Promote text to file"), tr("The selected text changed. Select the widget again."));
    return;
  }

  if (!m_editor.promoteText(path, overwrite)) {
    m_prompt.inform(tr("Promote text to file"), std::string(m_editor.error()));
  }
}

void TextFileDialog::save(bool replace) {
  if (m_body->text() == m_original) {
    m_dialog.accept();
    return;
  }

  if (m_editor.selectedPath() != m_selection || m_editor.selectedTextPath() != m_target) {
    m_prompt.inform(tr("Save text file"), tr("The selected widget changed. Select the original widget before saving."));
    return;
  }

  const auto current = m_editor.selectedText();
  if (!current.has_value()) {
    m_prompt.inform(tr("Save text file"), tr("The original file is unavailable. Your edits are still open."));
    return;
  }

  if (!replace && *current != m_original) {
    m_prompt.ask(tr("Text file changed"), trFormat("{} changed outside Designer. Save your edits over the new contents?", displayName(m_target)),
                 [this] {
                   save(true);
                 },
                 {});
    return;
  }

  if (!m_editor.saveSelectedText(m_body->text())) {
    m_prompt.inform(tr("Save text file"), std::string(m_editor.error()));
    return;
  }

  m_dialog.accept();
}

bool TextFileDialog::isOpen() const {
  return m_picker.isOpen() || m_dialog.isOpen() || m_prompt.isOpen();
}

void TextFileDialog::poll() {
  m_picker.poll();

  if (m_picker.isOpen()) {
    m_native = m_picker.isNative();
  }
}

void TextFileDialog::focus(Widget* widget) {
  m_body->setFocused(widget == m_body);
  m_save->setFocused(widget == m_save);
  m_cancel->setFocused(widget == m_cancel);
}

void TextFileDialog::layout(Rect viewport) {
  m_dialog.layoutIn(viewport, {.width = 720, .height = 520});
  const auto inner = m_dialog.contentsRect().inset(Margins::uniform(14));
  const float height = util::min(inner.height, m_footer.metrics().height);
  m_footer.layout({.x = inner.x, .y = inner.bottom() - height, .width = inner.width, .height = height}, {m_save, m_cancel, nullptr});

  const bool saveFirst = m_save->geometry().x < m_cancel->geometry().x;
  m_save->setTabIndex(saveFirst ? 1 : 2);
  m_cancel->setTabIndex(saveFirst ? 2 : 1);
  m_body->setGeometry(inner.inset({.bottom = height + 12}));
}

void TextFileDialog::handle(const render::InputEvent& event, Rect viewport) {
  using enum render::InputEventType;

  if (m_prompt.isOpen()) {
    m_prompt.handle(event, viewport);
    return;
  }

  if (m_picker.isOpen()) {
    m_picker.handle(event, viewport);
    return;
  }

  if (!m_dialog.isOpen()) {
    return;
  }

  if (event.type == KeyEscape) {
    m_dialog.reject();
    return;
  }

  if (event.type == KeySave) {
    save();
    return;
  }

  layout(viewport);

  if (m_dialog.handleMove(event, viewport)) {
    return;
  }

  const Vec2 point{.x = event.x, .y = event.y};

  for (auto* button : {m_save, m_cancel}) {
    const bool inside = button->geometry().contains(point);

    if (event.type == MouseMove || event.type == MouseLeave || event.type == FocusLost) {
      button->setHovered(event.type == MouseMove && inside);

      if (event.type != MouseMove || event.leftButtonHeld == false) {
        button->setPressed(false);
      }
    }

    if (event.type == MouseDown && event.button == 1 && inside) {
      focus(button);
      button->setPressed(true);
      return;
    }

    if (event.type == MouseUp && event.button == 1 && button->isPressed()) {
      button->setPressed(false);

      if (inside) {
        button->click();
      }

      return;
    }
  }

  if (event.type == MouseDown && event.button == 1 && m_body->geometry().contains(point)) {
    focus(m_body);
  }

  if (event.type == KeyTab || (!m_body->isFocused() && (event.type == KeyEnter || event.type == KeySpace))) {
    FocusChain(m_dialog).handleEvent(event);
  } else if (m_body->isFocused() || event.type == MouseMove || event.type == MouseLeave || event.type == MouseWheel || event.type == FocusLost) {
    m_body->handleEvent(event);
  } else if (event.type == KeyRight || event.type == KeyLeft) {
    focus(m_save->isFocused() ? m_cancel : m_save);
  }
}

void TextFileDialog::render(render::Renderer& renderer, const Theme& theme, Rect viewport) {
  if (m_dialog.isOpen()) {
    layout(viewport);
    renderer.drawRectFilled(viewport, Color::fromHex(0, .3f));
    m_dialog.render(renderer, theme);
  }

  m_picker.render(renderer, theme);
  m_prompt.render(renderer, theme, viewport);
}
} // namespace glacier
