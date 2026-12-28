#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace glacier {
class Resource {
public:
  struct Entry {
    std::string_view path;
    std::span<const std::uint8_t> compressed;
    std::size_t size;
  };

  // The resource compiler emits static data with process lifetime.
  static bool mount(std::span<const Entry> entries);
  [[nodiscard]] static bool exists(std::string_view path);
  [[nodiscard]] static std::vector<std::string> children(std::string_view directory = ":/");
  [[nodiscard]] static std::optional<std::vector<std::uint8_t>> read(std::string_view path);
  // Check the expanded size before allocating the decompression buffer.
  [[nodiscard]] static std::optional<std::vector<std::uint8_t>> read(std::string_view path, std::size_t limit);
};
} // namespace glacier
