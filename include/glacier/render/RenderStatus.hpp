#pragma once

#include "glacier/core/DiagnosticBag.hpp"

namespace glacier::render {
// Resource operations keep their existing signatures. Failures leave the
// last good data intact and can be inspected on the resource that failed.
class RenderStatus {
public:
  [[nodiscard]] const DiagnosticBag& diagnostics() const noexcept {
    return m_diagnostics;
  }

  [[nodiscard]] const std::string& lastError() const noexcept {
    return m_diagnostics.lastError();
  }

protected:
  mutable DiagnosticBag m_diagnostics;
};
} // namespace glacier::render
