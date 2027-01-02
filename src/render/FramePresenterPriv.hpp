#pragma once

#include "render/backends/Graphics.hpp"
#include <atomic>
#include <cstddef>
#include <semaphore>
#include <stop_token>
#include <thread>
#include <vector>

namespace glacier::render::detail {
// The presenter borrows its window's frame until the next pass. Its owner
// waits before reusing the frame and destroys the presenter first.
class FramePresenter {
public:
  FramePresenter(Graphics& graphics, Frame& frame)
  : m_graphics(graphics)
  , m_frame(frame)
  , m_worker([this](const std::stop_token& stop) {
    run(stop);
  }) {}

  ~FramePresenter() {
    wait();
    m_worker.request_stop();
    m_wake.release();
  }

  FramePresenter(const FramePresenter&) = delete;
  FramePresenter(FramePresenter&&) = delete;
  FramePresenter& operator=(const FramePresenter&) = delete;
  FramePresenter& operator=(FramePresenter&&) = delete;

  bool pending() const {
    return m_pending.load();
  }

  void wait() const {
    m_pending.wait(true);
  }

  void submit(unsigned width, unsigned height) {
    m_width = width;
    m_height = height;
    // Other windows can overwrite the shared index staging buffer while
    // this window presents. All other Vulkan inputs already belong to it.
    m_indices.assign(m_frame.indices.begin(), m_frame.indices.end());
    m_frame.indices = m_indices;

    m_pending.store(true);
    m_wake.release();
  }

private:
  void run(const std::stop_token& stop) {
    for (;;) {
      m_wake.acquire();
      if (stop.stop_requested()) {
        return;
      }

      m_graphics.render(m_frame, m_width, m_height);
      m_graphics.present();
      m_pending.store(false);
      m_pending.notify_one();
    }
  }

  Graphics& m_graphics;
  Frame& m_frame;
  std::vector<std::byte> m_indices;
  unsigned m_width{};
  unsigned m_height{};
  std::atomic<bool> m_pending;
  std::binary_semaphore m_wake{0};
  std::jthread m_worker;
};
} // namespace glacier::render::detail
