#pragma once
#include "glacier/widgets/buttons/PushButton.hpp"
#include <array>
#include <initializer_list>
#include <optional>

namespace glacier {
enum class DialogAlignment {
  Left,
  Center,
  Right,
  Split
};

enum class DialogRole {
  Accept,
  Reject,
  Apply
};

struct DialogButtonMetrics {
  float width = 80;
  float height = 28;
  float spacing = 6;
  DialogAlignment alignment = DialogAlignment::Right;
  std::array<DialogRole, 3> order{DialogRole::Accept, DialogRole::Reject, DialogRole::Apply};
  [[nodiscard]] static DialogButtonMetrics system();
};

// Buttons are supplied by role. Omit unused roles with nullptr.
class DialogButtonBox {
public:
  using Buttons = std::array<PushButton*, 3>;
  DialogButtonBox();

  // A user preference takes precedence over per-dialog client defaults.
  static void setUserAlignment(std::optional<DialogAlignment> alignment) {
    s_userAlignment = alignment;
  }

  static std::optional<DialogAlignment> userAlignment() {
    return s_userAlignment;
  }

  void refresh();

  void setMetrics(DialogButtonMetrics metrics) {
    m_metrics = metrics;
  }

  void setAlignment(std::optional<DialogAlignment> alignment) {
    m_alignment = alignment;
  }

  [[nodiscard]] DialogButtonMetrics metrics() const;
  void layout(Rect bounds, Buttons buttons) const;
  // Preview a pending user choice without changing any other dialog. nullopt follows the system.
  void previewAlignment(Rect bounds, Buttons buttons, std::optional<DialogAlignment> alignment) const;
  // The caller owns the optional widgets. Hidden controls reserve no space.
  void layout(Rect bounds, Buttons buttons, std::initializer_list<Widget*> leading) const;

private:
  static void arrange(Rect bounds, Buttons buttons, std::initializer_list<Widget*> leading, DialogButtonMetrics style);
  static inline std::optional<DialogAlignment> s_userAlignment;
  DialogButtonMetrics m_metrics;
  std::optional<DialogAlignment> m_alignment;
};
} // namespace glacier
