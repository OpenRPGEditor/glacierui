#ifndef GLACIER_LAYOUT_TEXT_PRIV_HPP
#define GLACIER_LAYOUT_TEXT_PRIV_HPP

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace glacier::layoutText {
inline constexpr std::size_t gkMaxTextSize = 1024UZ * 1024UZ;

// guic can validate the reference without opening the file. Use the same
// portable spelling on all hosts, including when handling Windows paths.
inline bool validTextPath(std::string_view name) {
  if (name.starts_with(":/")) {
    name.remove_prefix(2);
  }

  if (name.empty() || name.starts_with('/') || name.ends_with('/') || name.contains('\0') || name.find_first_of("\\:") != std::string_view::npos) {
    return false;
  }

  while (!name.empty()) {
    const auto slash = name.find('/');
    const auto part = name.substr(0, slash);
    if (part.empty() || part == ".." || (part == "." && slash == std::string_view::npos)) {
      return false;
    }

    if (slash == std::string_view::npos) {
      break;
    }

    name.remove_prefix(slash + 1);
  }

  return true;
}

[[nodiscard]] std::optional<std::string> readText(const std::filesystem::path& directory, std::string_view name, std::size_t limit = gkMaxTextSize);

// A resource can be displayed but never edited through the filesystem.
[[nodiscard]] std::filesystem::path editableTextPath(const std::filesystem::path& layout, std::string_view name, bool create = false);
[[nodiscard]] bool writeText(const std::filesystem::path& layout, std::string_view name, std::string_view text, bool overwrite, bool create);
} // namespace glacier::layoutText

#endif
