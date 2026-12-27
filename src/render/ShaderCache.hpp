#pragma once
#include <cstdint>
#include <filesystem>
#ifdef __APPLE__
#include <memory>
#endif
#include <span>
#include <string_view>
#include <vector>

namespace glacier::render {
class ShaderCache {
public:
  ShaderCache(std::string_view backend, std::string_view identity, std::span<const unsigned> vertex = {}, std::span<const unsigned> fragment = {});

  [[nodiscard]] const std::filesystem::path& file() const {
    return m_file;
  }

  std::vector<uint8_t> load() const;
  void store(std::span<const uint8_t> data) const;

  // Native Metal functions are process objects, never serialized pointers.
#ifdef __APPLE__
  std::shared_ptr<void> loadFunction() const;
  void storeFunction(std::shared_ptr<void> function) const;
#endif

private:
  std::uint64_t m_key{};
  std::filesystem::path m_file;
};
} // namespace glacier::render
