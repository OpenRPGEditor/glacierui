#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace glacier::platform {
struct ProcessOptions {
  std::filesystem::path directory;
  std::vector<std::string> removedPrefixes;
  std::vector<std::pair<std::string, std::string>> variables;
  bool capture{};
  std::size_t outputLimit{};
  std::size_t errorLimit{};
};

struct ProcessResult {
  std::string output;
  std::string errorOutput;
  std::string error;
  std::int64_t pid{-1};
  int status{-1};
  bool truncated{};

  bool append(bool diagnostic, const char* bytes, std::size_t count, const ProcessOptions& options);
};

class ChildProcess {
public:
  ChildProcess() = default;
  ChildProcess(const ChildProcess&) = delete;
  ChildProcess& operator=(const ChildProcess&) = delete;
  ChildProcess(ChildProcess&&) = delete;
  ChildProcess& operator=(ChildProcess&&) = delete;

  virtual ~ChildProcess() = default;
  virtual bool poll(ProcessResult& result) = 0;
  virtual void stop() = 0;
};

// Keep platform-specific native handles and command line quoting private.
std::unique_ptr<ChildProcess> launchProcess(const std::filesystem::path& program, const std::vector<std::string>& arguments, const ProcessOptions& options, ProcessResult& result);
} // namespace glacier::platform
