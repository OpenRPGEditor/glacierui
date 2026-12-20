#pragma once

#include "glacier/widgets/windows/Window.hpp"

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

  void layoutIn(Rect area, Size desired);
  bool handleMove(const render::InputEvent& event, Rect area);

  void setOpen(bool open) noexcept {
    m_dragging = false;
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
  void closeFromTitleBar() override {
    reject();
  }

  bool m_movable = true;
  bool m_dragging = false;
  bool m_positioned = false;
  Vec2 m_offset{};
  DialogCode m_result = DialogCode::Rejected;
};

} // namespace glacier
