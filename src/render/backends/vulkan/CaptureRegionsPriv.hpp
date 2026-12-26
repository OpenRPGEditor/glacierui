#ifndef GLACIER_RENDER_VULKAN_CAPTURE_REGIONS_PRIV_HPP
#define GLACIER_RENDER_VULKAN_CAPTURE_REGIONS_PRIV_HPP

#include "glacier/render/FrameReadback.hpp"
#include "glacier/util/Math.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <map>
#include <span>
#include <vector>

namespace glacier::render::detail {

// Copy destinations cannot overlap. Split at Y boundaries so merging horizontal
// runs never overwrites unchanged pixels inside an L-shaped union.
inline std::vector<PixelRegion> captureRegions(std::span<const PixelRegion> regions, std::uint32_t width, std::uint32_t height) {
  const auto clip = [](std::int64_t value, std::uint32_t limit) {
    return static_cast<std::int32_t>(util::clamp<std::int64_t>(value, 0, limit));
  };

  std::vector<PixelRegion> clipped;
  std::vector<std::int32_t> edges;
  for (const auto& rect : regions) {
    const auto left = clip(rect.x, width);
    const auto top = clip(rect.y, height);
    const auto right = clip(static_cast<std::int64_t>(rect.x) + rect.width, width);
    const auto bottom = clip(static_cast<std::int64_t>(rect.y) + rect.height, height);
    if (left < right && top < bottom) {
      clipped.push_back({.x = left, .y = top, .width = right - left, .height = bottom - top});
      edges.push_back(top);
      edges.push_back(bottom);
    }
  }

  if (clipped.size() < 2) {
    return clipped;
  }

  std::ranges::sort(edges);
  std::ranges::sort(clipped, {}, &PixelRegion::x);
  std::vector<PixelRegion> runs;
  for (std::size_t index = 1; index < edges.size(); ++index) {
    const auto top = edges.at(index - 1);
    const auto bottom = edges.at(index);
    if (top == bottom) {
      continue;
    }

    for (const auto& rect : clipped) {
      if (rect.y > top || rect.y + rect.height <= top) {
        continue;
      }

      if (!runs.empty() && runs.back().y == top && rect.x <= runs.back().x + runs.back().width) {
        auto& previous = runs.back();
        previous.width = util::max(previous.width, rect.x + rect.width - previous.x);
      } else {
        runs.push_back({.x = rect.x, .y = top, .width = rect.width, .height = bottom - top});
      }
    }
  }

  return runs;
}

// Keep only populated byte runs. Materialize transparent gaps only when
// the caller explicitly asks for a full RGBA array.
class CaptureRuns {
  std::map<std::size_t, std::vector<std::uint8_t>> m_runs;

public:
  void clear() {
    m_runs.clear();
  }

  [[nodiscard]] bool empty() const {
    return m_runs.empty();
  }

  void write(std::size_t offset, std::span<const std::uint8_t> bytes) {
    auto run = m_runs.upper_bound(offset);
    if (run != m_runs.begin() && offset - std::prev(run)->first <= std::prev(run)->second.size()) {
      --run;
    } else {
      run = m_runs.try_emplace(run, offset);
    }

    const auto end = offset + bytes.size();
    auto& pixels = run->second;
    if (end > run->first + pixels.size()) {
      pixels.resize(end - run->first);
      auto next = std::next(run);
      while (next != m_runs.end() && next->first <= end) {
        const auto& previous = next->second;
        if (next->first + previous.size() > end) {
          const auto tail = std::span(previous).subspan(end - next->first);
          pixels.insert(pixels.end(), tail.begin(), tail.end());
        }

        next = m_runs.erase(next);
      }
    }

    std::memcpy(pixels.data() + (offset - run->first), bytes.data(), bytes.size());
  }

  void read(std::vector<std::uint8_t>& output, std::size_t bytes) const {
    output.assign(bytes, 0);
    for (const auto& [offset, pixels] : m_runs) {
      std::memcpy(output.data() + offset, pixels.data(), pixels.size());
    }
  }
};

} // namespace glacier::render::detail

#endif
