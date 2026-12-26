#include "glacier/widgets/dialogs/ModalStack.hpp"

#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/platform/RenderWindow.hpp"
#include "glacier/render/Renderer.hpp"
#include <algorithm>
#include <cstddef>
#include <memory>
#include <utility>

namespace glacier {
bool ModalStack::Entry::active() const {
  return !session.expired() && dialog->isOpen();
}

void ModalStack::prune() const {
  std::erase_if(m_stack, [](const auto& entry) {
    return !entry->active();
  });
}

bool ModalStack::push(Dialog& dialog, Handler handler) {
  prune();
  if (!dialog.isOpen() || !handler || std::ranges::any_of(m_stack, [&](const auto& entry) {
        return entry->dialog == &dialog;
      })) {
    return false;
  }

  if (!dialog.m_session) {
    dialog.m_session = std::make_shared<Dialog::Session>();
  }

  m_stack.push_back(std::make_shared<Entry>(&dialog, dialog.m_session, std::move(handler)));
  return true;
}

bool ModalStack::remove(Dialog& dialog) {
  prune();
  return std::erase_if(m_stack, [&](const auto& entry) {
           return entry->dialog == &dialog;
         }) != 0;
}

Dialog* ModalStack::top() const {
  prune();
  return m_stack.empty() ? nullptr : m_stack.back()->dialog;
}

std::size_t ModalStack::size() const {
  prune();
  return m_stack.size();
}

bool ModalStack::empty() const {
  return top() == nullptr;
}

bool ModalStack::handle(const render::InputEvent& event, Rect viewport) {
  using enum render::InputEventType;
  if (event.type == Quit) {
    return false;
  }

  // A second button may be pressed before the dismissing button is released.
  if (event.type == MouseUp && m_releases.erase(event.button) != 0) {
    return true;
  }

  if (event.type == FocusLost) {
    m_releases.clear();
  } else if (event.type == MouseDown) {
    m_releases.erase(event.button);
  }

  if (empty()) {
    return false;
  }

  // Keep the callable alive if the handler dismisses its dialog, pushes
  // another prompt, or removes itself during the callback.
  const auto current = m_stack.back();
  current->handle(event, viewport);
  prune();
  if (event.type == MouseDown && (m_stack.empty() || m_stack.back() != current)) {
    m_releases.insert(event.button);
  }

  return true;
}

void ModalStack::render(render::Renderer& renderer, const Theme& theme) {
  prune();
  const auto visible = m_stack;
  for (const auto& entry : visible) {
    if (entry->active() && std::ranges::contains(m_stack, entry)) {
      entry->dialog->render(renderer, theme);
    }
  }
}
} // namespace glacier
