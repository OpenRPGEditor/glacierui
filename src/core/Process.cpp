#include "glacier/core/Process.hpp"

#include "platform/ProcessPriv.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <stop_token>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace glacier {
namespace fs = std::filesystem;

namespace {
bool invalidName(const std::string& name) {
  return name.empty() || name.contains('=') || name.contains('\0');
}

bool invalidPath(const fs::path& path) {
  return path.native().contains(fs::path::value_type{});
}

const std::string gkEmptyText;
} // namespace

bool platform::ProcessResult::append(bool diagnostic, const char* bytes, std::size_t count, const ProcessOptions& options) {
  auto& text = diagnostic ? errorOutput : output;
  const auto limit = diagnostic ? options.errorLimit : options.outputLimit;
  const auto available = limit - std::min(text.size(), limit);
  text.append(bytes, std::min(count, available));
  if (count > available) {
    truncated = true;
    error = "Process output limit exceeded";
    return false;
  }

  return true;
}

struct Process::State {
  platform::ProcessOptions options;
  platform::ProcessResult result;
  std::unique_ptr<platform::ChildProcess> child;
  fs::path program;
  std::vector<std::string> arguments;
  bool attempted{};

  State() = default;
  State(const State&) = delete;
  State& operator=(const State&) = delete;
  State(State&&) = delete;
  State& operator=(State&&) = delete;

  ~State() {
    if (child) {
      child->stop();
    }
  }
};

Process::Process()
: m_state(std::make_unique<State>()) {}

Process::Process(fs::path program, std::vector<std::string> arguments, bool redirectOutput)
: Process() {
  m_state->program = std::move(program);
  m_state->arguments = std::move(arguments);
  if (redirectOutput) {
    setOutputLimits(4UZ * 1024 * 1024, 128UZ * 1024);
  }
}

Process::~Process() = default;

Process::Process(Process&&) noexcept = default;

Process& Process::operator=(Process&&) noexcept = default;

Process::State& Process::state() {
  if (!m_state) {
    m_state = std::make_unique<State>();
  }

  return *m_state;
}

void Process::setWorkingDirectory(fs::path directory) {
  state().options.directory = std::move(directory);
}

void Process::setOutputLimits(std::size_t outputBytes, std::size_t errorBytes) {
  auto& options = state().options;
  options.capture = true;
  options.outputLimit = outputBytes;
  options.errorLimit = errorBytes;
}

void Process::setEnvironmentVariable(std::string name, std::string value) {
  state().options.variables.emplace_back(std::move(name), std::move(value));
}

void Process::removeEnvironmentPrefix(std::string prefix) {
  state().options.removedPrefixes.push_back(std::move(prefix));
}

bool Process::start(const fs::path& program, const std::vector<std::string>& arguments) {
  auto& state = this->state();
  if (running()) {
    return false;
  }

  state.attempted = true;
  state.result = {};
  const auto& options = state.options;
  if (program.empty() || invalidPath(program) || invalidPath(options.directory) ||
      std::ranges::any_of(arguments,
                          [](const std::string& argument) {
                            return argument.contains('\0');
                          }) ||
      std::ranges::any_of(options.removedPrefixes, invalidName) || std::ranges::any_of(options.variables, [](const auto& variable) {
        return invalidName(variable.first) || variable.second.contains('\0');
      })) {
    state.result.error = "Invalid process arguments, working directory or environment";
    return false;
  }

  state.child = platform::launchProcess(program, arguments, options, state.result);
  return state.child != nullptr;
}

bool Process::exec() {
  if (!m_state || (!m_state->attempted && !start(m_state->program, m_state->arguments))) {
    return true;
  }

  return !running();
}

bool Process::running() {
  if (!m_state || !m_state->child) {
    return false;
  }

  if (m_state->child->poll(m_state->result)) {
    return true;
  }

  if (!m_state->result.error.empty()) {
    m_state->child->stop();
    m_state->result.status = -1;
  }

  m_state->child.reset();
  return false;
}

bool Process::waitForFinished(std::chrono::milliseconds timeout, const std::stop_token& stopToken) {
  if (!m_state || !m_state->attempted) {
    return false;
  }

  const auto began = std::chrono::steady_clock::now();
  while (running()) {
    if (stopToken.stop_requested() || std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - began) >= timeout) {
      stop();
      m_state->result.error = stopToken.stop_requested() ? "Process cancelled" : "Process timed out";
      return false;
    }

    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }

  return error().empty();
}

void Process::stop() {
  if (m_state && m_state->child) {
    m_state->child->stop();
    m_state->child.reset();
    m_state->result.status = -1;
    m_state->result.error = "Process stopped";
  }
}

int Process::status() const noexcept {
  return m_state ? m_state->result.status : -1;
}

std::int64_t Process::pid() const noexcept {
  return m_state ? m_state->result.pid : -1;
}

bool Process::truncated() const noexcept {
  return m_state && m_state->result.truncated;
}

const std::string& Process::output() const noexcept {
  return m_state ? m_state->result.output : gkEmptyText;
}

const std::string& Process::errorOutput() const noexcept {
  return m_state ? m_state->result.errorOutput : gkEmptyText;
}

const std::string& Process::error() const noexcept {
  return m_state ? m_state->result.error : gkEmptyText;
}
} // namespace glacier
