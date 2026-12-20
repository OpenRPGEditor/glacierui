#pragma once

#include "glacier/widgets/dialogs/FileDialog.hpp"
#include <atomic>

namespace glacier::detail {
struct NativeFileDialog {
  enum class Status {
    Waiting,
    Failed,
    Cancelled,
    Selected
  };

  std::atomic<Status> status{Status::Waiting};
  std::filesystem::path path;

  static std::shared_ptr<NativeFileDialog> show(render::RenderWindow& owner, const FileDialog::Options& options);
};

inline std::string pathText(const std::filesystem::path& path) {
  const auto text = path.u8string();
  return {reinterpret_cast<const char*>(text.data()), text.size()};
}

inline std::filesystem::path fromText(std::string_view text) {
  return std::filesystem::path(std::u8string(text.begin(), text.end()));
}
} // namespace glacier::detail
