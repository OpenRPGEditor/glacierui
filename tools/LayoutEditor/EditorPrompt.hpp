#pragma once

#include "glacier/widgets/dialogs/Dialog.hpp"
#include "glacier/widgets/dialogs/DialogButtonBox.hpp"
#include "glacier/widgets/input/ScrollBar.hpp"

#include <functional>
#include <vector>

namespace glacier {
class EditorPrompt {
public:
  EditorPrompt();
  void ask(std::string title, std::string message, std::function<void()> save, std::function<void()> discard);
  void inform(std::string title, std::string message);

  [[nodiscard]] bool isOpen() const {
    return m_dialog.isOpen();
  }

  void handle(const render::InputEvent& event, Rect viewport);
  void render(render::Renderer& renderer, const Theme& theme, Rect viewport);

private:
  void finish(PushButton* button);
  void layout(Rect viewport);
  void wrap(float width);
  Dialog m_dialog{""};
  DialogButtonBox m_footer;
  PushButton* m_save = m_dialog.emplaceChild<PushButton>();
  PushButton* m_cancel = m_dialog.emplaceChild<PushButton>();
  PushButton* m_discard = m_dialog.emplaceChild<PushButton>();
  ScrollBar m_scroll;
  std::function<void()> m_onSave;
  std::function<void()> m_onDiscard;
  std::string m_message;
  std::vector<std::string_view> m_lines;
  Rect m_body{};
  float m_lineHeight{};
  float m_wrapWidth{};
  std::uint64_t m_metricsRevision{};
};
} // namespace glacier
