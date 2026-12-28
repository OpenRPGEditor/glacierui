#ifndef GLACIER_TEXT_FILE_DIALOG_PRIV_HPP
#define GLACIER_TEXT_FILE_DIALOG_PRIV_HPP

#include "EditorPrompt.hpp"
#include "glacier/core/Action.hpp"
#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/core/Widget.hpp"
#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/dialogs/DialogButtonBox.hpp"
#include "glacier/widgets/dialogs/FileDialog.hpp"

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace glacier {
class LayoutEditor;
class TextEdit;

class TextFileDialog {
public:
  explicit TextFileDialog(LayoutEditor& editor, render::RenderWindow* owner = nullptr);

  [[nodiscard]] Action& action() {
    return m_action;
  }

  // Resolve the selection when Edit opens, never during the regular frame loop.
  void prepare(const std::filesystem::path& layout, bool enabled = true);
  [[nodiscard]] bool isOpen() const;
  void poll();
  void handle(const render::InputEvent& event, Rect viewport);
  void render(render::Renderer& renderer, const Theme& theme, Rect viewport);

private:
  void open();
  void chosen();
  void promote(const std::filesystem::path& path, bool overwrite);
  void save(bool replace = false);
  void layout(Rect viewport);
  void focus(Widget* widget);

  LayoutEditor& m_editor;
  render::RenderWindow* m_owner;
  Action m_action;
  FileDialog m_picker;
  EditorPrompt m_prompt;
  Dialog m_dialog{""};
  DialogButtonBox m_footer;
  TextEdit* m_body;
  PushButton* m_save = m_dialog.emplaceChild<PushButton>();
  PushButton* m_cancel = m_dialog.emplaceChild<PushButton>();

  std::filesystem::path m_layout;
  std::filesystem::path m_target;
  std::vector<std::size_t> m_selection;
  std::string m_original;
  bool m_native{};
};
} // namespace glacier

#endif
