#include "widgets/containers/LayoutTextPriv.hpp"

#include "glacier/core/Resource.hpp"
#include "glacier/util/Math.hpp"
#include "glacier/widgets/containers/WidgetFactory.hpp"

#include <chrono>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#if defined(__unix__) || defined(__APPLE__)
#include <cerrno>
#include <fcntl.h>
#include <stdio.h> // NOLINT(modernize-deprecated-headers) POSIX renameat is outside the C++ cstdio interface.
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#else
#include <fstream>
#include <ios>
#endif

namespace glacier {
namespace fs = std::filesystem;

bool WidgetFactory::setTextDirectory(const fs::path& directory) {
  if (directory.empty()) {
    m_textDirectory.clear();
    return true;
  }

  std::error_code error;
  auto root = fs::canonical(directory, error);
  if (error || !fs::is_directory(root, error)) {
    m_textDirectory.clear();
    return false;
  }

  m_textDirectory = std::move(root);
  return true;
}

namespace layoutText {
namespace {
fs::path textPath(const fs::path& directory, std::string_view name, bool create) {
  if (!directory.is_absolute() || !validTextPath(name) || name.starts_with(":/")) {
    return {};
  }

  const fs::path relative(std::u8string(name.begin(), name.end()));
  auto file = (directory / relative).lexically_normal();
  std::error_code error;
  if (fs::canonical(file.parent_path(), error) != file.parent_path() || error) {
    return {};
  }

  const auto status = fs::symlink_status(file, error);
  if (status.type() == fs::file_type::not_found && create) {
    return file;
  }

  if (error || !fs::is_regular_file(status)) {
    return {};
  }

  if (fs::file_size(file, error) > gkMaxTextSize || error) {
    return {};
  }

  return file;
}

#if defined(__unix__) || defined(__APPLE__)
constexpr mode_t gkPermissions = 0777;
constexpr mode_t gkDefaultMode = 0666;

// Pin every directory component before opening the leaf. A concurrent rename
// must not redirect a read or a staged replacement through a symlink.
class Descriptor {
public:
  explicit Descriptor(int file)
  : m_file(file) {}

  Descriptor(const Descriptor&) = delete;
  Descriptor& operator=(const Descriptor&) = delete;

  Descriptor(Descriptor&&) = delete;
  Descriptor& operator=(Descriptor&&) = delete;

  ~Descriptor() {
    close();
  }

  [[nodiscard]] int get() const {
    return m_file;
  }

  bool close() {
    const auto file = std::exchange(m_file, -1);
    return file < 0 || ::close(file) == 0;
  }

  bool enter(const fs::path& directory) {
    if (m_file < 0) {
      return false;
    }

    for (const auto& part : directory.relative_path()) {
      const int next = ::openat(m_file, part.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
      if (next < 0) {
        return false;
      }

      close();
      m_file = next;
    }

    return m_file >= 0;
  }

private:
  int m_file;
};

std::optional<std::string> readFile(const fs::path& path, std::size_t limit) {
  Descriptor parent(::open("/", O_RDONLY | O_DIRECTORY | O_CLOEXEC));
  if (!parent.enter(path.parent_path())) {
    return {};
  }

  const Descriptor input(::openat(parent.get(), path.filename().c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK));
  struct stat info{};
  if (input.get() < 0 || ::fstat(input.get(), &info) != 0 || !S_ISREG(info.st_mode) || info.st_size < 0 || std::cmp_greater(info.st_size, limit)) {
    return {};
  }

  std::string text(static_cast<std::size_t>(info.st_size), '\0');
  std::size_t offset = 0;
  while (offset < text.size()) {
    const auto count = ::read(input.get(), text.data() + offset, text.size() - offset);
    if (count < 0 && errno == EINTR) {
      continue;
    }

    if (count <= 0) {
      return {};
    }

    offset += static_cast<std::size_t>(count);
  }

  char extra{};
  if (::read(input.get(), &extra, 1) != 0) {
    return {};
  }

  return text;
}

bool publish(const fs::path& path, const std::string& temporary, std::string_view text, bool replace) {
  Descriptor parent(::open("/", O_RDONLY | O_DIRECTORY | O_CLOEXEC));
  if (!parent.enter(path.parent_path())) {
    return false;
  }

  const auto name = path.filename();
  struct stat info{};
  if (replace && (::fstatat(parent.get(), name.c_str(), &info, AT_SYMLINK_NOFOLLOW) != 0 || !S_ISREG(info.st_mode))) {
    return false;
  }

  const auto mode = replace ? info.st_mode & gkPermissions : gkDefaultMode;
  Descriptor output(::openat(parent.get(), temporary.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, mode));
  if (output.get() < 0) {
    return false;
  }

  while (!text.empty()) {
    const auto count = ::write(output.get(), text.data(), text.size());
    if (count < 0 && errno == EINTR) {
      continue;
    }

    if (count <= 0) {
      break;
    }

    text.remove_prefix(static_cast<std::size_t>(count));
  }

  bool saved = output.close() && text.empty();
  if (saved) {
    // A hard-link install cannot overwrite a file that appeared after the picker.
    saved = replace ? ::renameat(parent.get(), temporary.c_str(), parent.get(), name.c_str()) == 0 : ::linkat(parent.get(), temporary.c_str(), parent.get(), name.c_str(), 0) == 0;
  }

  if (!saved || !replace) {
    static_cast<void>(::unlinkat(parent.get(), temporary.c_str(), 0));
  }

  return saved;
}
#else
std::optional<std::string> readFile(const fs::path& path, std::size_t limit) {
  std::ifstream input(path, std::ios::binary | std::ios::ate);
  const auto size = input.tellg();
  if (size < 0 || size > static_cast<std::streamoff>(limit)) {
    return {};
  }

  std::string text(static_cast<std::size_t>(size), '\0');
  if (!input.seekg(0).read(text.data(), static_cast<std::streamsize>(text.size())) || input.peek() != std::char_traits<char>::eof() || input.bad()) {
    return {};
  }

  return text;
}

bool publish(const fs::path& path, const std::string& temporary, std::string_view text, bool replace) {
  const auto staged = path.parent_path() / temporary;
  std::ofstream output(staged, std::ios::binary | std::ios::noreplace);
  if (!output) {
    return false;
  }

  output.write(text.data(), static_cast<std::streamsize>(text.size()));
  output.close();

  std::error_code error;
  if (output) {
    if (replace) {
      fs::rename(staged, path, error);
    } else {
      fs::create_hard_link(staged, path, error);
    }
  }

  const bool saved = output && !error;
  if (!saved || !replace) {
    fs::remove(staged, error);
  }

  return saved;
}
#endif
} // namespace

std::optional<std::string> readText(const fs::path& directory, std::string_view name, std::size_t limit) {
  limit = util::min(limit, gkMaxTextSize);
  if (name.starts_with(":/")) {
    const auto bytes = Resource::read(name, limit);
    if (!bytes) {
      return {};
    }

    return std::string(bytes->begin(), bytes->end());
  }

  const auto path = textPath(directory, name, false);
  if (path.empty()) {
    return {};
  }

  return readFile(path, limit);
}

fs::path editableTextPath(const fs::path& layout, std::string_view name, bool create) {
  const auto target = textPath(layout.parent_path(), name, create);
  if (target.empty() || target == layout) {
    return {};
  }

  std::error_code error;
  if (fs::exists(target, error) && fs::equivalent(layout, target, error)) {
    return {};
  }

  return error ? fs::path{} : target;
}

bool writeText(const fs::path& layout, std::string_view name, std::string_view text, bool overwrite, bool create) {
  if (text.size() > gkMaxTextSize) {
    return false;
  }

  const auto target = editableTextPath(layout, name, create);
  if (target.empty()) {
    return false;
  }

  std::error_code error;
  const bool exists = fs::exists(target, error);
  if (error || (exists ? !overwrite : !create)) {
    return false;
  }

  const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
  return publish(target, ".glacier-text-" + std::to_string(stamp), text, exists);
}
} // namespace layoutText
} // namespace glacier
