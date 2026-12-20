#pragma once
#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

namespace glacier::render {
class ShaderCache {
public:
  ShaderCache(std::string_view backend, std::string_view identity, std::span<const unsigned> vertex = {}, std::span<const unsigned> fragment = {});
  std::vector<uint8_t> load() const;
  void store(std::span<const uint8_t> data) const;

private:
  std::filesystem::path m_file;
};
} // namespace glacier::render
