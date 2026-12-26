#include "DEVELOPER.hpp"
#include "glacier/core/Application.hpp"
#include "glacier/core/DiagnosticBag.hpp"
#include "glacier/widgets/containers/JsonLayout.hpp"
#include "glacier/widgets/containers/LayoutEditor.hpp"
#include "glacier/widgets/core/FocusChain.hpp"
#include "glacier/widgets/core/Widget.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <memory>
#include <print>
#include <source_location>
#include <string>
#include <string_view>

namespace {
using glacier::Application;
using glacier::JsonLayout;

bool check(bool success, const std::source_location source = std::source_location::current()) {
  if (!success) {
    std::println("Developer layout check failed on line {}", source.line());
  }

  return success;
}

bool exercise(JsonLayout& form) {
  form.setGeometry({.x = 0, .y = 0, .width = 450, .height = 300});
  auto* probe = form.widget("probe");
  auto* manual = form.widget("manual");
  const auto* button = form.widget("run");
  if (!check(probe != nullptr && manual != nullptr && button != nullptr && form.widget("always") != nullptr)) {
    return false;
  }

  const auto canFocus = [&form, button] {
    const auto controls = glacier::FocusChain(form).controls();
    return std::ranges::find(controls, button) != controls.end();
  };
  const auto collapsed = form.sizeHint().height;
  probe->setVisible(true);
  if (!check(!probe->isVisible() && !manual->isVisible() && !canFocus())) {
    return false;
  }

  auto toggle = probe->visibilityChanged.connectScoped([](bool shown) {
    if (shown) {
      Application::setDeveloperMode(false);
    }
  });

  Application::setDeveloperMode(true);
  toggle.disconnect();
  if (!check(!Application::developerMode() && !probe->isVisible() && !canFocus())) {
    return false;
  }

  int changes{};
  const auto changed = probe->visibilityChanged.connectScoped([&changes](bool) {
    ++changes;
  });
  Application::setDeveloperMode(true);
  Application::setDeveloperMode(true);
  if (!check(probe->isVisible() && changes == 1 && !manual->isVisible() && canFocus() && form.sizeHint().height > collapsed)) {
    return false;
  }

  if (!check(form.setValue("probe", "live state"))) {
    return false;
  }

  probe->setFocused(true);
  probe->setPressed(true);
  Application::setDeveloperMode(false);
  if (!check(!probe->isFocused() && !probe->isPressed() && !canFocus() && form.sizeHint().height == collapsed)) {
    return false;
  }

  manual->setVisible(true);
  if (!check(!manual->isVisible())) {
    return false;
  }

  Application::setDeveloperMode(true);
  const bool kept = check(form.widget("probe") == probe && form.value("probe") == "live state" && changes == 3 && manual->isVisible());
  Application::setDeveloperMode(false);
  return kept;
}

bool checkLifetime(std::string_view source) {
  glacier::DiagnosticBag diagnostics;
  const auto before = Application::developerModeChanged().slotCount();
  auto other = std::make_unique<JsonLayout>();
  auto remove = Application::developerModeChanged().connectScoped([&other](bool) {
    other.reset();
  });

  if (!check(other->load(source, diagnostics))) {
    return false;
  }

  // An emission snapshots its subscribers, including the now deleted layout.
  Application::setDeveloperMode(true);
  remove.disconnect();
  if (!check(!other && Application::developerModeChanged().slotCount() == before)) {
    return false;
  }

  JsonLayout form;
  if (!check(form.load(source, diagnostics))) {
    return false;
  }

  bool replaced = false;
  auto* probe = form.widget("probe");
  if (!check(probe != nullptr)) {
    return false;
  }

  probe->visibilityChanged.connect([&](bool) {
    replaced = form.load(R"({"type":"Label","id":"replacement"})", diagnostics);
  });

  Application::setDeveloperMode(false);
  return check(replaced && form.widget("replacement") != nullptr && form.widget("probe") == nullptr && Application::developerModeChanged().slotCount() == before);
}
} // namespace

int main(int count, const char* const* args) {
  if (count != 2) {
    return 2;
  }

  std::ifstream input(args[1]);
  const std::string source{std::istreambuf_iterator<char>(input), {}};
  glacier::DiagnosticBag diagnostics;
  JsonLayout form;
  if (!check(form.load(source, diagnostics)) || !exercise(form) || !check(form.load(glacier::generated::DEVELOPER, diagnostics)) || !exercise(form)) {
    return 1;
  }

  if (!check(!form.load(R"({"type":"Label","developerOnly":"true"})", diagnostics))) {
    return 1;
  }

  if (!checkLifetime(source)) {
    return 1;
  }

  glacier::LayoutEditor editor;
  if (!check(editor.setSource(source))) {
    return 1;
  }

  editor.setDesignMode(true);
  const auto* probe = editor.preview().widget("probe");
  const auto* original = form.widget("probe");
  if (!check(probe != nullptr && probe->isVisible() && original != nullptr && !original->isVisible())) {
    return 1;
  }

  editor.setDesignMode(false);
  if (!check(editor.preview().widget("probe") == probe && !probe->isVisible())) {
    return 1;
  }

#if GLACIER_DEV_LAYOUTS
  JsonLayout restored;
  glacier::DiagnosticBag messages;
  if (!check(restored.load(glacier::generated::DEVELOPER.toJson(), messages)) || !exercise(restored)) {
    return 1;
  }
#endif

  return 0;
}
