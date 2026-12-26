#include "glacier/Glacier.hpp"
#include <cstdio>
#include <source_location>

namespace {
int failures{};

void check(bool passed, std::source_location where = std::source_location::current()) {
  if (!passed) {
    std::fprintf(stderr, "Field interaction failed at %s:%u\n", where.function_name(), where.line());
    ++failures;
  }
}

template <class Field>
void disabledField() {
  Field field;
  const auto theme = glacier::Theme::glacier();
  const auto defaults = glacier::ControlStyle{theme.palette.textPrimary, theme.palette.base, theme.palette.border};
  field.setEnabled(false);
  const auto style = field.styled(theme, field.styleType(), defaults);
  check(style.foreground == theme.palette.textDisabled);
  check(style.background != defaults.background && style.border != defaults.border);
  check(field.setStyleSheet(std::string(field.styleType()) + ":disabled { color: #123456; background-color: #112233; border-color: #324152; }"));
  const auto custom = field.styled(theme, field.styleType(), defaults);
  check(custom.background == glacier::Color::fromHex(0x112233) && custom.border == glacier::Color::fromHex(0x324152) && custom.foreground == glacier::Color::fromHex(0x123456));
}
} // namespace

int main() {
  disabledField<glacier::SpinBox>();
  disabledField<glacier::DoubleSpinBox>();
  disabledField<glacier::LineEdit>();
  disabledField<glacier::ScriptEditor>();
  disabledField<glacier::ComboBox>();
  return failures != 0;
}
