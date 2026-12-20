#pragma once

#include "glacier/core/Object.hpp"
#include "glacier/core/Signal.hpp"

namespace glacier {

class Timer : public Object {
public:
  explicit Timer(double intervalSeconds = 1.0, Object* parent = nullptr)
  : Object(parent, "Timer")
  , m_interval(intervalSeconds) {}

  void start() noexcept {
    m_active = true;
    m_elapsed = 0.0;
  }

  void stop() noexcept {
    m_active = false;
    m_elapsed = 0.0;
  }

  void setInterval(double seconds) noexcept {
    m_interval = seconds;
  }

  [[nodiscard]] double interval() const noexcept {
    return m_interval;
  }

  void setSingleShot(bool singleShot) noexcept {
    m_singleShot = singleShot;
  }

  [[nodiscard]] bool isSingleShot() const noexcept {
    return m_singleShot;
  }

  [[nodiscard]] bool isActive() const noexcept {
    return m_active;
  }

  void tick(double deltaSeconds) {
    if (!m_active || deltaSeconds <= 0.0) {
      return;
    }

    m_elapsed += deltaSeconds;
    if (m_elapsed >= m_interval) {
      m_elapsed -= m_interval;
      if (m_singleShot) {
        m_active = false;
      }

      timeout.emit();
    }
  }

  Signal<> timeout;

private:
  double m_interval = 1.0;
  double m_elapsed = 0.0;
  bool m_singleShot = false;
  bool m_active = false;
};

} // namespace glacier
