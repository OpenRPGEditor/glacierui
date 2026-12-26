#include "ShaderCache.hpp"
#include "glacier/core/SettingsManager.hpp"
#include <chrono>
#include <cstddef>
#include <fstream>
#include <ios>
#include <mutex>
#include <utility>

namespace glacier::render {
namespace {
std::mutex cacheMutex;
constexpr std::size_t MAX_CACHE_SIZE = 64UZ * 1024 * 1024;

uint64_t checksum(std::span<const uint8_t> bytes, uint64_t hash = 14695981039346656037ull) {
  for (auto byte : bytes) {
    hash = (hash ^ byte) * 1099511628211ull;
  }

  return hash;
}
} // namespace

ShaderCache::ShaderCache(std::string_view backend, std::string_view identity, std::span<const unsigned> vertex, std::span<const unsigned> fragment) {
  auto key = checksum({reinterpret_cast<const uint8_t*>(identity.data()), identity.size()});
  for (auto data : {vertex, fragment}) {
    key = checksum({reinterpret_cast<const uint8_t*>(data.data()), data.size_bytes()}, key);
  }

  auto root = SettingsManager().configDirectory();
  if (root.is_absolute()) {
    m_file = root / "shader-cache" / (std::string(backend) + "-" + std::to_string(key) + ".bin");
  }
}

std::vector<uint8_t> ShaderCache::load() const {
  if (m_file.empty()) {
    return {};
  }

  std::lock_guard lock(cacheMutex);
  std::ifstream file(m_file, std::ios::binary | std::ios::ate);
  const std::streamoff size = file.tellg();
  if (size <= 8 || std::cmp_greater(size, MAX_CACHE_SIZE + 8)) {
    return {};
  }

  file.seekg(0);
  uint64_t expected;
  std::vector<uint8_t> bytes(size_t(size) - 8);
  if (!file.read(reinterpret_cast<char*>(&expected), 8) || !file.read(reinterpret_cast<char*>(bytes.data()), bytes.size()) || checksum(bytes) != expected) {
    return {};
  }

  return bytes;
}

void ShaderCache::store(std::span<const uint8_t> data) const {
  if (m_file.empty() || data.empty() || data.size() > MAX_CACHE_SIZE) {
    return;
  }

  std::lock_guard lock(cacheMutex);
  std::error_code ec;
  std::filesystem::create_directories(m_file.parent_path(), ec);
  if (ec) {
    return;
  }

  auto tmp = m_file;
  tmp += "." + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".tmp";
  std::ofstream file(tmp, std::ios::binary | std::ios::trunc);
  if (!file) {
    return;
  }

  auto hash = checksum(data);
  file.write(reinterpret_cast<const char*>(&hash), 8);
  file.write(reinterpret_cast<const char*>(data.data()), data.size());
  file.close();
  if (file) {
    std::filesystem::rename(tmp, m_file, ec);
  }

  if (!file || ec) {
    std::filesystem::remove(tmp, ec);
  }
}
} // namespace glacier::render
