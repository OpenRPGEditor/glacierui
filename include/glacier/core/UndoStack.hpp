#pragma once

#include "glacier/core/Object.hpp"
#include "glacier/core/Signal.hpp"

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace glacier {

class UndoCommand {
public:
  explicit UndoCommand(std::string text = {})
  : m_text(std::move(text)) {}

  virtual ~UndoCommand() = default;

  [[nodiscard]] std::string_view text() const noexcept {
    return m_text;
  }

  virtual void undo() = 0;
  virtual void redo() = 0;

private:
  std::string m_text;
};

class UndoStack : public Object {
public:
  explicit UndoStack(Object* parent = nullptr)
  : Object(parent, "UndoStack") {}

  void push(std::unique_ptr<UndoCommand> command) {
    if (!command) {
      return;
    }

    if (m_index < m_commands.size()) {
      m_commands.erase(m_commands.begin() + static_cast<std::ptrdiff_t>(m_index), m_commands.end());
    }

    command->redo();
    m_commands.push_back(std::move(command));
    m_index = m_commands.size();
    indexChanged.emit(m_index);
    cleanChanged.emit(isClean());
  }

  void undo() {
    if (!canUndo()) {
      return;
    }

    --m_index;
    m_commands[m_index]->undo();
    indexChanged.emit(m_index);
    cleanChanged.emit(isClean());
  }

  void redo() {
    if (!canRedo()) {
      return;
    }

    m_commands[m_index]->redo();
    ++m_index;
    indexChanged.emit(m_index);
    cleanChanged.emit(isClean());
  }

  void clear() {
    m_commands.clear();
    m_index = 0;
    m_cleanIndex = 0;
    indexChanged.emit(m_index);
    cleanChanged.emit(true);
  }

  void setClean() {
    m_cleanIndex = m_index;
    cleanChanged.emit(true);
  }

  [[nodiscard]] bool canUndo() const noexcept {
    return m_index > 0;
  }

  [[nodiscard]] bool canRedo() const noexcept {
    return m_index < m_commands.size();
  }

  [[nodiscard]] bool isClean() const noexcept {
    return m_index == m_cleanIndex;
  }

  [[nodiscard]] std::size_t index() const noexcept {
    return m_index;
  }

  [[nodiscard]] std::size_t count() const noexcept {
    return m_commands.size();
  }

  Signal<std::size_t> indexChanged;
  Signal<bool> cleanChanged;

private:
  std::vector<std::unique_ptr<UndoCommand>> m_commands;
  std::size_t m_index = 0;
  std::size_t m_cleanIndex = 0;
};

} // namespace glacier
