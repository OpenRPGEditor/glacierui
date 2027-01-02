// Antidote/moloader — Copyright (c) 2024 Phillip "Antidote" Stephens
// MIT license. See MoLoader.LICENSE.
#include "glacier/core/Translation.hpp"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <ios>
#include <optional>
#include <utility>

namespace glacier::moloader {
namespace {
// GNU manual, "The Format of GNU MO Files". Only the common descriptor
// tables are interpreted. Extra header fields can precede those tables.
constexpr size_t gkHeaderSize = 28;
constexpr std::uint32_t gkMagic = 0x950412de;
constexpr std::size_t gkMaxFileSize = 64UZ * 1024 * 1024;

class CatalogReader {
public:
  explicit CatalogReader(std::string_view data)
  : m_data(data) {}

  bool decode(TranslationCatalog& result) {
    if (m_data.size() < gkHeaderSize) {
      return false;
    }

    m_swap = read32(0) == std::byteswap(gkMagic);
    // The major occupies the high half (https://formats.kaitai.io/gettext_mo/).
    // An unknown minor still allows reading the common tables.
    if (read32(0) != gkMagic || (read32(4) >> 16U) > 1U) {
      return false;
    }

    const size_t entries = read32(8);
    const size_t keys = read32(12);
    const size_t values = read32(16);
    if (!tableFits(keys, entries, 8) || !tableFits(values, entries, 8) || !tableFits(read32(24), read32(20), 4)) {
      return false;
    }

    // Bound repeated scans and copies even if many descriptors alias one string.
    size_t remaining = gkMaxFileSize;
    for (size_t i = 0; i < entries; ++i) {
      const auto key = firstForm(keys + 8 * i, remaining);
      const auto value = firstForm(values + 8 * i, remaining);
      if (!key || !value) {
        return false;
      }

      if (!key->empty() && !value->empty()) {
        result.insert_or_assign(std::string(*key), std::string(*value));
      }
    }

    return true;
  }

private:
  std::uint32_t read32(size_t position) const {
    std::uint32_t raw;
    std::memcpy(&raw, m_data.data() + position, sizeof(raw));
    return m_swap ? std::byteswap(raw) : raw;
  }

  bool tableFits(size_t start, size_t count, size_t stride) const {
    return count == 0 || (start >= gkHeaderSize && start <= m_data.size() && count <= (m_data.size() - start) / stride);
  }

  // Glacier's singular lookup preserves a context prefix and uses the first
  // form of a plural entry. The descriptor spans all forms except the final NUL.
  std::optional<std::string_view> firstForm(size_t descriptor, size_t& remaining) const {
    const size_t length = read32(descriptor);
    const size_t start = read32(descriptor + 4);
    if (start < gkHeaderSize || start >= m_data.size() || length >= m_data.size() - start || length > remaining) {
      return std::nullopt;
    }

    if (m_data[start + length] != '\0') {
      return std::nullopt;
    }

    remaining -= length;
    const auto forms = m_data.substr(start, length);
    return forms.substr(0, forms.find('\0'));
  }

  std::string_view m_data;
  bool m_swap = false;
};
} // namespace

bool merge(const std::filesystem::path& file, TranslationCatalog& destination) {
  std::ifstream stream(file, std::ios::ate | std::ios::binary);
  const std::streamoff size = stream.tellg();
  if (std::cmp_less(size, gkHeaderSize) || std::cmp_greater(size, gkMaxFileSize)) {
    return false;
  }

  std::string buffer(static_cast<size_t>(size), '\0');
  stream.seekg(0);
  if (!stream.read(buffer.data(), static_cast<std::streamsize>(size))) {
    return false;
  }

  return mergeBytes(buffer, destination);
}

bool mergeBytes(std::string_view buffer, TranslationCatalog& destination) {
  if (buffer.size() > gkMaxFileSize) {
    return false;
  }

  TranslationCatalog incoming;
  if (!CatalogReader(buffer).decode(incoming)) {
    return false;
  }

  // Transfer only keys that the incoming catalog did not override.
  incoming.merge(destination);
  destination.swap(incoming);
  return true;
}
} // namespace glacier::moloader
