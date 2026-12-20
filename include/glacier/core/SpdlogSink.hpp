#pragma once

#include "glacier/core/DiagnosticBag.hpp"

#include <spdlog/logger.h>

namespace glacier {

// The logger must outlive the bag.
inline DiagnosticBag::Sink spdlogSink(spdlog::logger& logger) {
  return [&logger](const Diagnostic& diagnostic) {
    using enum Diagnostic::Severity;
    switch (diagnostic.severity) {
    case Info:
      logger.info("{}", diagnostic.message);
      break;
    case Warning:
      logger.warn("{}", diagnostic.message);
      break;
    case Error:
      logger.error("{}", diagnostic.message);
      break;
    }
  };
}

} // namespace glacier
