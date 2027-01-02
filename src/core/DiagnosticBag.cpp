#include "glacier/core/DiagnosticBag.hpp"

#include <cstdio>
#include <version>
#if defined(__cpp_lib_print)
#include <print>
#endif

namespace glacier {
namespace {
void printDiagnostic(const Diagnostic& diagnostic) {
  using enum Diagnostic::Severity;
  const auto* level = diagnostic.severity == Error ? "error" : diagnostic.severity == Warning ? "warning" : "info";
#if defined(__cpp_lib_print)
  std::println(stderr, "[{}] {}", level, diagnostic.message);
#else
  const auto line = std::format("[{}] {}\n", level, diagnostic.message);
  std::fwrite(line.data(), 1, line.size(), stderr);
#endif
}
} // namespace

DiagnosticBag::DiagnosticBag()
: m_sink(printDiagnostic) {}

void DiagnosticBag::add(Diagnostic::Severity severity, std::string message) {
  m_entries.push_back({severity, std::move(message)});
  if (severity == Diagnostic::Severity::Error) {
    ++m_errors;
  }

  if (m_sink) {
    m_sink(m_entries.back());
  }
}

const std::string& DiagnosticBag::lastError() const noexcept {
  for (auto it = m_entries.rbegin(); it != m_entries.rend(); ++it) {
    if (it->severity == Diagnostic::Severity::Error) {
      return it->message;
    }
  }

  static const std::string skEmpty;
  return skEmpty;
}

void DiagnosticBag::clear() noexcept {
  m_entries.clear();
  m_errors = 0;
}
} // namespace glacier
