#pragma once

#include <algorithm>
#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

namespace glacier {

using ConnectionId = std::uint64_t;

class ScopedConnection {
public:
  ScopedConnection() = default;

  explicit ScopedConnection(std::function<void()> disconnectFn)
  : m_disconnectFn(std::move(disconnectFn)) {}

  ScopedConnection(const ScopedConnection&) = delete;
  ScopedConnection& operator=(const ScopedConnection&) = delete;

  ScopedConnection(ScopedConnection&& other) noexcept
  : m_disconnectFn(std::exchange(other.m_disconnectFn, nullptr)) {}

  ScopedConnection& operator=(ScopedConnection&& other) noexcept {
    if (this != &other) {
      disconnect();
      m_disconnectFn = std::exchange(other.m_disconnectFn, nullptr);
    }

    return *this;
  }

  ~ScopedConnection() {
    disconnect();
  }

  void disconnect() {
    if (m_disconnectFn) {
      auto fn = std::exchange(m_disconnectFn, nullptr);
      fn();
    }
  }

  [[nodiscard]] bool connected() const noexcept {
    return static_cast<bool>(m_disconnectFn);
  }

private:
  std::function<void()> m_disconnectFn;
};

template <typename... Args>
class Signal {
public:
  using Slot = std::function<void(Args...)>;

  Signal() = default;

  ConnectionId connect(Slot slot) {
    const ConnectionId id = ++m_nextId;
    m_slots.push_back(Entry{id, std::move(slot)});
    return id;
  }

  [[nodiscard]] ScopedConnection connectScoped(Slot slot) {
    const ConnectionId id = connect(std::move(slot));
    return ScopedConnection([this, id]() {
      disconnect(id);
    });
  }

  bool disconnect(ConnectionId id) {
    const auto it = std::find_if(m_slots.begin(), m_slots.end(), [id](const Entry& entry) {
      return entry.id == id;
    });

    if (it == m_slots.end()) {
      return false;
    }

    m_slots.erase(it);
    return true;
  }

  void clear() {
    m_slots.clear();
  }

  void emit(Args... args) const {
    // Copy snapshot so slots can safely connect/disconnect during emission.
    const auto snapshot = m_slots;
    for (const auto& entry : snapshot) {
      if (entry.slot) {
        entry.slot(args...);
      }
    }
  }

  [[nodiscard]] std::size_t slotCount() const noexcept {
    return m_slots.size();
  }

private:
  struct Entry {
    ConnectionId id = 0;
    Slot slot;
  };

  ConnectionId m_nextId = 0;
  std::vector<Entry> m_slots;
};

} // namespace glacier
