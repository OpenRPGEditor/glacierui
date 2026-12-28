#include "glacier/core/Resource.hpp"

#include <climits>
#include <cstddef>
#include <limits>
#include <map>
#include <mutex>
#include <zlib.h>

namespace glacier {
namespace {
struct ResourceRegistry {
  std::map<std::string, Resource::Entry, std::less<>> files;
  std::mutex mutex;
};

ResourceRegistry& registry() {
  static ResourceRegistry instance;
  return instance;
}

bool validPath(std::string_view path) {
  if (!path.starts_with(":/") || path.ends_with('/') || path.contains("//")) {
    return false;
  }

  path.remove_prefix(2);
  while (!path.empty()) {
    const auto separator = path.find('/');
    const auto component = path.substr(0, separator);
    if (component == "." || component == ".." || component.find_first_of("\\:") != std::string_view::npos || component.contains('\0')) {
      return false;
    }

    if (separator == std::string_view::npos) {
      break;
    }

    path.remove_prefix(separator + 1);
  }

  return true;
}
} // namespace

bool Resource::mount(std::span<const Entry> entries) {
  if (entries.empty()) {
    return false;
  }

  auto& resources = registry();
  std::scoped_lock lock(resources.mutex);

  // Validate the entire archive before making any of its files visible.
  decltype(resources.files) pending;
  for (const auto& entry : entries) {
    if (!validPath(entry.path) || entry.compressed.empty() || entry.size > ULONG_MAX || entry.compressed.size() > ULONG_MAX) {
      return false;
    }

    if (resources.files.contains(entry.path) || !pending.emplace(entry.path, entry).second) {
      return false;
    }
  }

  resources.files.merge(pending);
  return true;
}

bool Resource::exists(std::string_view path) {
  auto& resources = registry();
  std::scoped_lock lock(resources.mutex);
  return resources.files.contains(path);
}

std::vector<std::string> Resource::children(std::string_view directory) {
  std::string prefix(directory);
  if (!prefix.ends_with('/')) {
    prefix += '/';
  }

  auto& resources = registry();
  std::scoped_lock lock(resources.mutex);
  std::vector<std::string> children;
  for (auto it = resources.files.lower_bound(prefix); it != resources.files.end() && it->first.starts_with(prefix); ++it) {
    const auto relative = std::string_view(it->first).substr(prefix.size());
    const auto name = relative.substr(0, relative.find('/'));
    if (children.empty() || children.back() != name) {
      children.emplace_back(name);
    }
  }

  return children;
}

std::optional<std::vector<std::uint8_t>> Resource::read(std::string_view path) {
  return read(path, std::numeric_limits<std::size_t>::max());
}

std::optional<std::vector<std::uint8_t>> Resource::read(std::string_view path, std::size_t limit) {
  Entry entry{};
  {
    auto& resources = registry();
    std::scoped_lock lock(resources.mutex);
    const auto it = resources.files.find(path);
    if (it == resources.files.end() || it->second.size > limit) {
      return std::nullopt;
    }

    entry = it->second;
  }

  // zlib needs a writable destination even for a valid zero-byte file.
  std::vector<std::uint8_t> bytes(entry.size == 0 ? 1 : entry.size);
  auto size = static_cast<uLongf>(bytes.size());
  const auto result = uncompress(bytes.data(), &size, entry.compressed.data(), static_cast<uLong>(entry.compressed.size()));
  if (result != Z_OK || size != entry.size) {
    return std::nullopt;
  }

  bytes.resize(size);
  return bytes;
}
} // namespace glacier
