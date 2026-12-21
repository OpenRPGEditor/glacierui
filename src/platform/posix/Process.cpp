#include "platform/ProcessPriv.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <csignal>
#include <cstddef>
#include <cstdlib>
#include <fcntl.h>
#include <filesystem>
#include <memory>
#include <spawn.h>
#include <string>
#include <string_view>
#include <sys/types.h>
#include <sys/wait.h>
#include <system_error>
#include <unistd.h>
#include <utility>
#include <vector>

#ifdef __APPLE__
#include <crt_externs.h>
#endif

namespace glacier::platform {
namespace {
namespace fs = std::filesystem;

std::string message(int code) {
  return std::error_code(code, std::generic_category()).message();
}

struct Descriptor {
  int value{-1};

  Descriptor() = default;
  Descriptor(const Descriptor&) = delete;
  Descriptor& operator=(const Descriptor&) = delete;

  Descriptor(Descriptor&&) = delete;
  Descriptor& operator=(Descriptor&&) = delete;

  ~Descriptor() {
    close();
  }

  void close() {
    if (value >= 0) {
      ::close(std::exchange(value, -1));
    }
  }
};

struct Pipe {
  Descriptor reader;
  Descriptor writer;

  int create() {
    std::array<int, 2> ends{};
#ifdef __linux__
    if (::pipe2(ends.data(), O_CLOEXEC) != 0) {
#else
    if (::pipe(ends.data()) != 0) {
#endif
      return errno;
    }

    reader.value = ends.front();
    writer.value = ends.back();
    for (auto* end : {&reader, &writer}) {
      if (end->value <= STDERR_FILENO) {
        const int moved = ::fcntl(end->value, F_DUPFD_CLOEXEC, STDERR_FILENO + 1);
        if (moved < 0) {
          return errno;
        }

        end->close();
        end->value = moved;
      }

#ifndef __linux__
      if (::fcntl(end->value, F_SETFD, FD_CLOEXEC) < 0) {
        return errno;
      }
#endif
    }

    return ::fcntl(reader.value, F_SETFL, O_NONBLOCK) < 0 ? errno : 0;
  }

  bool readAvailable(bool diagnostic, ProcessResult& result, const ProcessOptions& limits) {
    std::array<char, 16384> bytes{};
    // A continuously writing child must not monopolize a UI frame.
    for (int attempt = 0; reader.value >= 0 && attempt < 16; ++attempt) {
      const auto count = ::read(reader.value, bytes.data(), bytes.size());
      if (count > 0) {
        if (!result.append(diagnostic, bytes.data(), static_cast<std::size_t>(count), limits)) {
          return false;
        }
      } else if (count == 0) {
        reader.close();
        break;
      } else if (errno == EAGAIN || errno == EWOULDBLOCK) {
        break;
      } else if (errno != EINTR) {
        result.error = message(errno);
        return false;
      }
    }

    return true;
  }
};

struct Actions {
  posix_spawn_file_actions_t files{};
  int error{::posix_spawn_file_actions_init(&files)};

  Actions() = default;
  Actions(const Actions&) = delete;
  Actions& operator=(const Actions&) = delete;
  Actions(Actions&&) = delete;
  Actions& operator=(Actions&&) = delete;

  ~Actions() {
    if (error == 0) {
      ::posix_spawn_file_actions_destroy(&files);
    }
  }

  int configure(const ProcessOptions& options, Pipe& output, Pipe& diagnostic) {
    if (error != 0) {
      return error;
    }

    int code = ::posix_spawn_file_actions_addopen(&files, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
    if (code == 0 && !options.directory.empty()) {
      code = ::posix_spawn_file_actions_addchdir_np(&files, options.directory.c_str());
    }

    if (options.capture) {
      for (auto* stream : {&output, &diagnostic}) {
        if (code != 0) {
          return code;
        }

        code = stream->create();
        if (code == 0) {
          code = ::posix_spawn_file_actions_adddup2(&files, stream->writer.value, stream == &output ? STDOUT_FILENO : STDERR_FILENO);
        }
      }
    }

#if defined(__GLIBC__) && defined(__GLIBC_PREREQ)
#if __GLIBC_PREREQ(2, 34)
    if (code == 0) {
      code = ::posix_spawn_file_actions_addclosefrom_np(&files, STDERR_FILENO + 1);
    }
#endif
#endif
    return code;
  }
};

bool startsWith(std::string_view name, std::string_view prefix) {
  const auto upper = [](char letter) {
    return letter >= 'a' && letter <= 'z' ? static_cast<char>(letter - 'a' + 'A') : letter;
  };

  return name.size() >= prefix.size() && std::ranges::equal(name.substr(0, prefix.size()), prefix, {}, upper, upper);
}

std::vector<std::string> environment(const ProcessOptions& options) {
  std::vector<std::string> entries;
#ifdef __APPLE__
  const char* const* inherited = *_NSGetEnviron();
#else
  const char* const* inherited = ::environ;
#endif
  for (const char* const* entry = inherited; entry != nullptr && *entry != nullptr; ++entry) {
    const std::string_view line(*entry);
    const auto name = line.substr(0, line.find('='));
    if (!std::ranges::any_of(options.removedPrefixes, [name](const auto& prefix) {
          return startsWith(name, prefix);
        })) {
      entries.emplace_back(line);
    }
  }

  for (const auto& [name, value] : options.variables) {
    const auto prefix = name + '=';
    std::erase_if(entries, [&](const auto& line) {
      return line.starts_with(prefix);
    });

    entries.push_back(prefix + value);
  }

  return entries;
}

std::vector<char*> pointers(std::vector<std::string>& values) {
  std::vector<char*> data;
  data.reserve(values.size() + 1);
  for (auto& value : values) {
    data.push_back(value.data());
  }

  data.push_back(nullptr);
  return data;
}

class PosixChild final : public ChildProcess {
public:
  explicit PosixChild(const ProcessOptions& options) {
    m_limits.outputLimit = options.outputLimit;
    m_limits.errorLimit = options.errorLimit;
  }

  int start(const fs::path& program, const std::vector<std::string>& arguments, const ProcessOptions& options, ProcessResult& result) {
    Actions actions;
    if (const auto error = actions.configure(options, m_output, m_diagnostic)) {
      return error;
    }

    std::vector<std::string> command{program.native()};
    command.insert(command.end(), arguments.begin(), arguments.end());
    auto variables = environment(options);
    auto argv = pointers(command);
    auto env = pointers(variables);
    pid_t child{};
    const int error = ::posix_spawnp(&child, program.c_str(), &actions.files, nullptr, argv.data(), env.data());
    if (error != 0) {
      return error;
    }

    m_pid = child;
    result.pid = child;
    m_output.writer.close();
    m_diagnostic.writer.close();
    return 0;
  }

  bool poll(ProcessResult& result) override {
    if (!readOutput(result)) {
      return false;
    }

    int status{};
    const auto child = ::waitpid(m_pid, &status, WNOHANG);
    if (child == 0 || (child < 0 && errno == EINTR)) {
      return true;
    }

    if (child < 0) {
      const int code = errno;
      if (code == ECHILD) {
        m_pid = -1;
      }

      result.error = message(code);
      return false;
    }

    m_pid = -1;
    // Drain data written between the read and waitpid. Descendants may
    // still hold a pipe, so completion never waits for a second process.
    if (readOutput(result)) {
      result.status = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
    }

    return false;
  }

  void stop() override {
    if (m_pid <= 0) {
      return;
    }

    ::kill(m_pid, SIGKILL);
    while (::waitpid(m_pid, nullptr, 0) < 0 && errno == EINTR) {
    }

    m_pid = -1;
  }

private:
  bool readOutput(ProcessResult& result) {
    return m_output.readAvailable(false, result, m_limits) && m_diagnostic.readAvailable(true, result, m_limits);
  }

  ProcessOptions m_limits;
  Pipe m_output;
  Pipe m_diagnostic;
  pid_t m_pid{-1};
};
} // namespace

std::unique_ptr<ChildProcess> launchProcess(const fs::path& program, const std::vector<std::string>& arguments, const ProcessOptions& options, ProcessResult& result) {
  auto child = std::make_unique<PosixChild>(options);
  if (const int code = child->start(program, arguments, options, result)) {
    result.error = message(code);
    return {};
  }

  return child;
}
} // namespace glacier::platform
