#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace glacier {
class SourcePair {
public:
  explicit SourcePair(const std::filesystem::path& layout);
  [[nodiscard]] static std::string symbol(const std::filesystem::path& header);
  [[nodiscard]] static std::filesystem::path sourcePath(std::filesystem::path header);
  [[nodiscard]] std::string relativeHeader(const std::filesystem::path& header) const;
  [[nodiscard]] std::filesystem::path find(std::string_view destination) const;

private:
  [[nodiscard]] bool generated(const std::filesystem::path& header) const;
  std::filesystem::path m_root;
  std::filesystem::path m_default;
};
} // namespace glacier
