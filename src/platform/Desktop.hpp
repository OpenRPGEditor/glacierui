#pragma once
#include "glacier/core/Theme.hpp"
#include "glacier/widgets/dialogs/DialogButtonBox.hpp"

namespace glacier::platform {
class Desktop {
public:
  virtual ~Desktop() = default;
  virtual DialogButtonMetrics dialogButtons() const = 0;
  [[nodiscard]] virtual Theme theme() const = 0;
  [[nodiscard]] static const Desktop& current();

protected:
  static Theme fromColors(Color window, Color button, Color base, Color text, Color highlight, Color highlightedText);
};
} // namespace glacier::platform
