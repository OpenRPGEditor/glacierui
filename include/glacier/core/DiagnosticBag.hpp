#pragma once

#include <format>
#include <functional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace glacier {

struct Diagnostic {
  enum class Severity {
    Info,
    Warning,
    Error
  };

  Severity severity;
  std::string message;
};

class DiagnosticBag {
public:
  using Sink = std::function<void(const Diagnostic&)>;

  DiagnosticBag();

  explicit DiagnosticBag(Sink sink)
  : m_sink(std::move(sink)) {}

  void add(Diagnostic::Severity severity, std::string message);

  template <typename... Args>
  void info(std::format_string<Args...> format, Args&&... args) {
    add(Diagnostic::Severity::Info, std::format(format, std::forward<Args>(args)...));
  }

  template <typename... Args>
  void warning(std::format_string<Args...> format, Args&&... args) {
    add(Diagnostic::Severity::Warning, std::format(format, std::forward<Args>(args)...));
  }

  template <typename... Args>
  void error(std::format_string<Args...> format, Args&&... args) {
    add(Diagnostic::Severity::Error, std::format(format, std::forward<Args>(args)...));
  }

  [[nodiscard]] std::span<const Diagnostic> entries() const noexcept {
    return m_entries;
  }

  [[nodiscard]] bool hasErrors() const noexcept {
    return m_errors != 0;
  }

  [[nodiscard]] const std::string& lastError() const noexcept;
  void clear() noexcept;

private:
  Sink m_sink;
  std::vector<Diagnostic> m_entries;
  std::size_t m_errors{};
};

} // namespace glacier
