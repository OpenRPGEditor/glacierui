#ifndef GLACIER_WIDGETS_INPUT_TEXT_CURSOR_HPP
#define GLACIER_WIDGETS_INPUT_TEXT_CURSOR_HPP

#include <cstddef>
#include <cstdint>

namespace glacier::detail {
// Byte offsets stay in storage order. A point at a wrap or a direction
// boundary additionally needs to remember which visible edge was hit.
struct TextCursor {
  enum class Edge : std::uint8_t {
    Primary,
    Leading,
    Trailing,
  };

  std::size_t offset{};
  bool previousRow{};
  Edge edge{};
};
} // namespace glacier::detail

#endif
