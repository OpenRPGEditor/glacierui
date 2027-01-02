#include "ShaderCache.hpp"
#include "glacier/core/SettingsManager.hpp"
#include <array>
#include <bit>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <mutex>
#include <span>

namespace glacier::render {
namespace {
namespace fs = std::filesystem;

std::mutex cacheMutex;
constexpr std::size_t gkMaxSize = 64UZ * 1024UZ * 1024UZ;
constexpr std::streamoff gkHeaderSize = sizeof(uint64_t);

uint64_t checksum(std::span<const std::byte> bytes, uint64_t hash = 14695981039346656037ULL) {
  for (const auto byte : bytes) {
    hash = (hash ^ std::to_integer<uint8_t>(byte)) * 1099511628211ULL;
  }

  return hash;
}
} // namespace

ShaderCache::ShaderCache(std::string_view backend, std::string_view identity, std::span<const unsigned> vertex, std::span<const unsigned> fragment) {
  const auto header = std::format("v2/{}/{}/{}/{}/", backend, identity.size(), vertex.size(), fragment.size());
  m_key = checksum(std::as_bytes(std::span(header)));
  m_key = checksum(std::as_bytes(std::span(identity)), m_key);

  for (const auto data : {vertex, fragment}) {
    m_key = checksum(std::as_bytes(data), m_key);
  }

  // Set the cache override before starting rendering threads.
  // NOLINTNEXTLINE(concurrency-mt-unsafe)
  const auto* directory = std::getenv("GLACIER_SHADER_CACHE_DIR");
  const auto root = directory != nullptr ? fs::path(directory) : SettingsManager().configDirectory() / "shader-cache";
  if (root.is_absolute()) {
    m_file = root / std::format("{}-{}.bin", backend, m_key);
  }
}

std::vector<uint8_t> ShaderCache::load() const {
  if (m_file.empty()) {
    return {};
  }

  std::lock_guard lock(cacheMutex);
  std::ifstream file(m_file, std::ios::binary | std::ios::ate);
  const std::streamoff size = file.tellg();
  if (size <= gkHeaderSize || size > static_cast<std::streamoff>(gkMaxSize) + gkHeaderSize) {
    return {};
  }

  file.seekg(0);
  std::array<char, gkHeaderSize> header{};
  std::vector<uint8_t> bytes(static_cast<std::size_t>(size - gkHeaderSize));
  void* destination = bytes.data();
  if (!file.read(header.data(), gkHeaderSize) || !file.read(static_cast<char*>(destination), static_cast<std::streamsize>(bytes.size())) ||
      checksum(std::as_bytes(std::span(bytes)), m_key) != std::bit_cast<uint64_t>(header)) {
    return {};
  }

  return bytes;
}

void ShaderCache::store(std::span<const uint8_t> data) const {
  if (m_file.empty() || data.empty() || data.size() > gkMaxSize) {
    return;
  }

  std::lock_guard lock(cacheMutex);
  std::error_code ec;
  fs::create_directories(m_file.parent_path(), ec);
  if (ec) {
    return;
  }

  auto tmp = m_file;
  tmp += "." + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".tmp";
  std::ofstream file(tmp, std::ios::binary | std::ios::trunc);
  if (!file) {
    return;
  }

  const auto hash = checksum(std::as_bytes(data), m_key);
  const auto header = std::bit_cast<std::array<char, gkHeaderSize>>(hash);
  const void* source = data.data();
  file.write(header.data(), gkHeaderSize);
  file.write(static_cast<const char*>(source), static_cast<std::streamsize>(data.size()));
  file.close();
  if (file) {
    fs::rename(tmp, m_file, ec);
  }

  if (!file || ec) {
    fs::remove(tmp, ec);
  }
}
} // namespace glacier::render
