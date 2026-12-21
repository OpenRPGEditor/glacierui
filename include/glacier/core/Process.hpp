#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <stop_token>
#include <string>
#include <vector>

namespace glacier {
// Owns one child process. Arguments are passed literally, without a shell.
// Poll from the thread that owns the process. Destruction stops any live child.
class Process {
public:
  Process();
  Process(std::filesystem::path program, std::vector<std::string> arguments, bool redirectOutput = true);
  ~Process();

  Process(const Process&) = delete;
  Process& operator=(const Process&) = delete;
  Process(Process&&) noexcept;
  Process& operator=(Process&&) noexcept;

  // Options affect the next launch. By default output goes to the parent.
  void setWorkingDirectory(std::filesystem::path directory);
  void setOutputLimits(std::size_t outputBytes, std::size_t errorBytes);
  void setEnvironmentVariable(std::string name, std::string value);
  void removeEnvironmentPrefix(std::string prefix);

  [[nodiscard]] bool start(const std::filesystem::path& program, const std::vector<std::string>& arguments = {});
  // Compatibility with the editor's nonblocking launch-and-poll loop.
  // Returns true on completion or failure. Repeated calls never relaunch.
  [[nodiscard]] bool exec();
  [[nodiscard]] bool running();
  // A timeout or a stop request terminates the child. Check status() for its exit code.
  [[nodiscard]] bool waitForFinished(std::chrono::milliseconds timeout, const std::stop_token& stop = {});
  void stop();

  [[nodiscard]] int status() const noexcept;
  [[nodiscard]] std::int64_t pid() const noexcept;
  [[nodiscard]] bool truncated() const noexcept;
  [[nodiscard]] const std::string& output() const noexcept;
  [[nodiscard]] const std::string& errorOutput() const noexcept;
  [[nodiscard]] const std::string& error() const noexcept;

private:
  struct State;
  State& state();
  std::unique_ptr<State> m_state;
};
} // namespace glacier
