#include "glacier/core/Process.hpp"

#include <chrono>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <span>
#include <stop_token>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace {
namespace fs = std::filesystem;

int child(std::span<char*> args) {
  const std::string_view mode(args.front());
  if (mode == "wait") {
    std::this_thread::sleep_for(std::chrono::seconds(8));
    return 3;
  }

  if (mode == "data") {
    const std::string line(1024, 'x');
    for (int count = 0; count < 96; ++count) {
      if (std::fwrite(line.data(), 1, line.size(), stdout) != line.size() || std::fwrite(line.data(), 1, line.size(), stderr) != line.size()) {
        return 6;
      }
    }

    return 0;
  }

  // This single-threaded child reads the environment before starting any work.
  const char* value = std::getenv("GLACIER_PROCESS_VALUE");
  if (value == nullptr || std::string_view(value) != "child only" || std::getenv("GLACIER_PROCESS_REMOVE_ME") != nullptr || std::getchar() != EOF) {
    return 4;
  }

  std::error_code error;
  const auto path = fs::current_path(error);
  if (error || path.filename() != "Process Working Directory") {
    return 5;
  }

  for (const auto* argument : args.subspan(1)) {
    std::cout << '<' << argument << '>';
  }

  std::cerr << "diagnostic";
  return 23;
}
} // namespace

int main(int count, char** arguments) {
  const std::span args(arguments, static_cast<std::size_t>(count));
  if (count > 1) {
    return child(args.subspan(1));
  }

  std::error_code error;
  const auto program = fs::absolute(args.front(), error);
  const auto wait = std::chrono::seconds(5);
  const auto directory = fs::current_path(error) / "Process Working Directory";
  fs::create_directories(directory, error);
  if (error) {
    return 1;
  }

  glacier::Process process;
  process.setWorkingDirectory(directory);
  process.setOutputLimits(128UZ * 1024, 128UZ * 1024);
  process.removeEnvironmentPrefix("glacier_process_");
  process.setEnvironmentVariable("GLACIER_PROCESS_VALUE", "initial");
  process.setEnvironmentVariable("GLACIER_PROCESS_VALUE", "child only");
  if (!process.start(program, {"echo", "", "words together", "quote\"here", "end\\", "$HOME", "&|*%"}) || process.pid() <= 0 || !process.waitForFinished(wait) || process.status() != 23 ||
      process.output() != "<><words together><quote\"here><end\\><$HOME><&|*%>" || process.errorOutput() != "diagnostic" || process.truncated()) {
    std::cerr << "Launch failed (" << process.status() << ") " << process.error() << " " << process.errorOutput() << "\n";
    return 2;
  }

  if (!process.start(program, {"data"}) || !process.waitForFinished(wait) || process.status() != 0 || process.output() != std::string(96UZ * 1024, 'x') || process.errorOutput() != process.output()) {
    return 3;
  }

  process.setOutputLimits(2048, 2048);
  if (!process.start(program, {"data"}) || process.waitForFinished(wait) || !process.truncated() || process.output().size() > 2048 || process.errorOutput().size() > 2048 || process.running()) {
    return 4;
  }

  if (process.start(directory / "no such program") || process.error().empty() || process.status() != -1 || process.running() || process.start(program, {std::string("a\0b", 3)})) {
    return 5;
  }

  if (!process.start(program, {"wait"}) || !process.running() || process.start(program)) {
    return 6;
  }

  glacier::Process running(std::move(process));
  std::stop_source stop;
  stop.request_stop();
  if (running.waitForFinished(wait, stop.get_token()) || running.running() || running.status() != -1 || running.error().empty()) {
    return 7;
  }

  if (!running.start(program, {"wait"}) || running.waitForFinished(std::chrono::milliseconds(10)) || running.running()) {
    return 8;
  }

  glacier::Process polled(program, {"data"});
  const auto deadline = std::chrono::steady_clock::now() + wait;
  while (!polled.exec() && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }

  if (!polled.exec() || polled.status() != 0 || polled.output().size() != 96UZ * 1024) {
    return 9;
  }

  fs::remove(directory, error);
  return error ? 10 : 0;
}
