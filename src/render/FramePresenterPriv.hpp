#pragma once

#include "render/backends/Graphics.hpp"
#include <atomic>
#include <cstddef>
#include <semaphore>
#include <stop_token>
#include <thread>
#include <vector>

namespace glacier::render::detail {
// One outstanding presentation per window. The caller retains the mutable
// texture lookup table and can immediately start recording the next frame.
class FramePresenter {
public:
  explicit FramePresenter(Graphics& graphics)
  : m_graphics(graphics)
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

  void submit(Frame& source, unsigned width, unsigned height) {
    m_width = width;
    m_height = height;
    m_frame.clear = source.clear;
    m_frame.vertices.swap(source.vertices);
    m_frame.batches.swap(source.batches);
    // Indices borrow the staging buffer, including across floating windows.
    m_indices.assign(source.indices.begin(), source.indices.end());
    m_frame.indices = m_indices;
    if (m_frame.pixelRevision != source.pixelRevision || m_frame.pixels.size() != source.pixels.size()) {
      m_frame.pixels = source.pixels;
      m_frame.pixelRevision = source.pixelRevision;
    }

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
  Frame m_frame;
  std::vector<std::byte> m_indices;
  unsigned m_width{};
  unsigned m_height{};
  std::atomic<bool> m_pending;
  std::binary_semaphore m_wake{0};
  std::jthread m_worker;
};
} // namespace glacier::render::detail
