#pragma once

#include "glacier/core/Theme.hpp"
#include "glacier/core/Types.hpp"
#include "glacier/render/Renderer.hpp"
#include "glacier/widgets/windows/Window.hpp"
#include <cstdint>
#include <memory>

namespace glacier {

enum class DialogCode : std::uint8_t {
  Rejected = 0,
  Accepted = 1,
};

class Dialog : public Window {
public:
  [[nodiscard]] std::string_view styleType() const noexcept override {
    return "Dialog";
  }

  explicit Dialog(std::string title, Rect initialBounds = {160.0f, 120.0f, 420.0f, 240.0f}, Widget* parent = nullptr)
  : Window(std::move(title), initialBounds, parent) {
    setClosable(true);
  }

  void setMovable(bool enabled) noexcept {
    m_movable = enabled;
    m_dragging = false;
  }

  bool isMovable() const noexcept {
    return m_movable;
  }

  void setResizable(bool enabled) noexcept;

  [[nodiscard]] bool isResizable() const noexcept {
    return m_resizable;
  }

  void render(render::Renderer& renderer, const Theme& theme) override;
  void layoutIn(Rect area, Size desired);
  bool handleMove(const render::InputEvent& event, Rect area);

  void setOpen(bool open) noexcept override {
    m_dragging = false;
    m_hotGrip = false;
    if (!open) {
      m_session.reset();
    }

    Window::setOpen(open);
  }

  void accept() {
    m_result = DialogCode::Accepted;
    setOpen(false);
    accepted.emit();
    finished.emit(m_result);
  }

  void reject() {
    m_result = DialogCode::Rejected;
    setOpen(false);
    rejected.emit();
    finished.emit(m_result);
  }

  [[nodiscard]] DialogCode result() const noexcept {
    return m_result;
  }

  Signal<> accepted;
  Signal<> rejected;
  Signal<DialogCode> finished;

private:
  friend class ModalStack;

  // Reopening the same dialog must not reactivate its previous handler.
  struct Session {};

  std::shared_ptr<Session> m_session;

  void closeFromTitleBar() override {
    reject();
  }

  enum class Edge : std::uint8_t {
    None,
    Start,
    End,
  };

  bool beginDrag(Vec2 point);
  void resizeTo(Vec2 point, Rect area);

  bool m_movable = true;
  bool m_dragging = false;
  bool m_positioned = false;
  bool m_resizable = false;
  bool m_hotGrip = false;
  Edge m_horizontal = Edge::None;
  Edge m_vertical = Edge::None;
  Vec2 m_offset{};
  Size m_requested{};
  DialogCode m_result = DialogCode::Rejected;
};

} // namespace glacier
