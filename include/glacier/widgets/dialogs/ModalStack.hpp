#ifndef GLACIER_WIDGETS_DIALOGS_MODAL_STACK_HPP
#define GLACIER_WIDGETS_DIALOGS_MODAL_STACK_HPP

#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"

#include "glacier/widgets/dialogs/Dialog.hpp"
#include <cstddef>
#include <functional>
#include <memory>
#include <set>
#include <vector>

namespace glacier {

// One stack per top-level window. A prompt can interrupt another dialog
// without closing it or committing its draft. Only the top receives input.
class ModalStack {
public:
  using Handler = std::function<void(const render::InputEvent&, Rect)>;

  ModalStack() = default;
  ~ModalStack() = default;
  ModalStack(ModalStack&&) = delete;
  ModalStack& operator=(ModalStack&&) = delete;
  ModalStack(const ModalStack&) = delete;
  ModalStack& operator=(const ModalStack&) = delete;

  bool push(Dialog& dialog, Handler handler);
  // Detaches a dialog without accepting or rejecting it.
  bool remove(Dialog& dialog);
  [[nodiscard]] Dialog* top() const;
  [[nodiscard]] std::size_t size() const;
  [[nodiscard]] bool empty() const;

  // Quit belongs to the application even when a modal has focus.
  bool handle(const render::InputEvent& event, Rect viewport);
  void render(render::Renderer& renderer, const Theme& theme);

private:
  struct Entry {
    Dialog* dialog;
    std::weak_ptr<Dialog::Session> session;
    Handler handle;
    [[nodiscard]] bool active() const;
  };

  void prune() const;
  mutable std::vector<std::shared_ptr<Entry>> m_stack;
  std::set<int> m_releases;
};
} // namespace glacier

#endif
