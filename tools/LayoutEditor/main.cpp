#include "glacier/core/Application.hpp"
#include "glacier/widgets/buttons/PushButton.hpp"
#include "glacier/widgets/containers/LayoutEditor.hpp"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <print>

namespace {
using namespace glacier;

constexpr auto Example = R"([
  "Workspace",
  {"type":"LineEdit","id":"name","placeholder":"Project name"},
  {"type":"CheckBox","id":"autosave","text":"Save automatically"},
  {"type":"PushButton","text":"Create workspace","action":"create"}
])";

bool snapshot(render::RenderWindow& window, const std::filesystem::path& file) {
  std::vector<uint8_t> pixels;
  uint32_t width{}, height{};
  if (!window.readPixelsRGBA8(pixels, width, height))
    return false;
  std::ofstream output(file, std::ios::binary);
  output << "P6\n" << width << ' ' << height << "\n255\n";
  for (size_t i = 0; i + 3 < pixels.size(); i += 4)
    output.write(reinterpret_cast<const char*>(pixels.data() + i), 3);
  output.close();
  return output.good();
}

bool handleButton(PushButton& button, const render::InputEvent& event) {
  using enum render::InputEventType;
  const bool hit = button.isEnabled() && button.geometry().contains({event.x, event.y});
  if (event.type == MouseMove)
    button.setHovered(hit);
  if (event.type == MouseDown && event.button == 1)
    button.setPressed(hit);
  if (event.type == FocusLost || event.type == MouseLeave) {
    button.setHovered(false);
    button.setPressed(false);
  }
  if (event.type != MouseUp || event.button != 1 || !button.isPressed())
    return false;
  button.setPressed(false);
  if (hit)
    button.click();
  return true;
}
} // namespace

int main(int argc, char** argv) {
  using namespace glacier;
  std::filesystem::path file, capture;
  bool profile = false;
  bool smoke = false;
  bool design = true;
  bool connect = false;
  for (int i = 1; i < argc; ++i) {
    const std::string_view arg = argv[i];
    if (arg == "--profile")
      profile = true;
    else if (arg == "--smoke")
      smoke = true;
    else if (arg == "--connections")
      connect = true;
    else if (arg == "--preview")
      design = false;
    else if (arg == "--snapshot" && i + 1 < argc)
      capture = argv[++i];
    else if (!arg.starts_with("--") && file.empty())
      file = argv[i];
    else {
      std::cerr << "Usage: glacier_editor [layout.json] [--preview] [--connections] [--snapshot preview.ppm] [--smoke] [--profile]\n";
      return 2;
    }
  }
  if (profile && (smoke || !capture.empty()))
    return 2;
  const bool example = file.empty() && smoke;
  if (file.empty())
    file = "layout.json";

  Application app("GlacierUI Layout Editor");
  render::Renderer renderer({.vsync = false, .initialWidth = 1100, .initialHeight = 660, .windowTitle = "GlacierUI Layout Editor"});
  auto& window = renderer.window();
  const auto theme = Theme::glacier();
  LayoutEditor editor;
  editor.setDesignMode(design);
  editor.setConnectionMode(connect);
  PushButton save("Save"), reload("Reload"), vsync("VSync");
  vsync.setCheckable(true);
  std::error_code ec;
  bool exists = !example && std::filesystem::exists(file, ec);
  if (ec) {
    std::cerr << ec.message() << '\n';
    return 1;
  }
  if (exists) {
    if (!editor.load(file) && editor.isValid()) {
      std::cerr << editor.error() << '\n';
      return 1;
    }
  } else {
    editor.setSource(Example);
  }

  std::string saved(editor.source());
  bool confirmReload = false;
  std::string message = exists ? "" : "New layout";
  editor.sourceChanged.connect([&](std::string_view text) {
    message = text == saved ? "" : "Unsaved changes";
    confirmReload = false;
  });
  vsync.clicked.connect([&] {
    if (!window.setVSync(vsync.isChecked())) {
      vsync.setChecked(!vsync.isChecked());
      message = "VSync setting unavailable";
    }
  });
  save.clicked.connect([&] {
    if (editor.save(file)) {
      exists = true;
      saved = editor.source();
      message = "Saved";
      confirmReload = false;
    }
  });
  reload.clicked.connect([&] {
    if (editor.source() != saved && !confirmReload) {
      confirmReload = true;
      message = "Reload again to discard changes";
      return;
    }
    if (editor.load(file) || !editor.isValid()) {
      saved = editor.source();
      message = "Reloaded";
    }
    confirmReload = false;
  });
  using Clock = std::chrono::steady_clock;
  constexpr int Warmup = 60;
  constexpr int Samples = 1000;
  std::array<std::vector<double>, 3> times;
  for (auto& series : times)
    series.reserve(Samples);
  int frame = 0;
  do {
    const auto start = Clock::now();
    const auto metrics = window.displayMetrics();
    const auto width = metrics.logicalViewportWidth();
    const auto height = metrics.logicalViewportHeight();
    editor.setGeometry({8, 52, util::max(0.f, width - 16), util::max(0.f, height - 60)});
    vsync.setGeometry({width - 288, 10, 84, 30});
    reload.setGeometry({width - 194, 10, 84, 30});
    save.setGeometry({width - 100, 10, 84, 30});
    reload.setEnabled(exists);
    save.setEnabled(editor.isValid());

    render::InputEvent event{};
    while (window.pollEvent(event)) {
      if (event.type == render::InputEventType::Quit)
        return 0;
      if (handleButton(vsync, event) || handleButton(save, event) || handleButton(reload, event))
        continue;
      editor.handleEvent(event);
    }
    const auto ready = Clock::now();
    renderer.beginFrame(theme);
    const auto& p = theme.palette;
    renderer.drawRectFilled({0, 0, width, 50}, p.surface);
    renderer.pushClipRect({0, 0, util::max(0.f, width - 298), 50});
    const auto name = file.filename().string();
    renderer.drawText({16, 14}, name, p.textPrimary);
    renderer.drawText({32 + renderer.measureText(name).width, 14}, message, p.textSecondary);
    renderer.popClipRect();
    vsync.render(renderer, theme);
    reload.render(renderer, theme);
    save.render(renderer, theme);
    editor.render(renderer, theme);
    const auto drawn = Clock::now();
    renderer.endFrame(capture.empty());
    if (profile && ++frame > Warmup) {
      const auto end = Clock::now();
      using Microseconds = std::chrono::duration<double, std::micro>;
      times[0].push_back(Microseconds(ready - start).count());
      times[1].push_back(Microseconds(drawn - ready).count());
      times[2].push_back(Microseconds(end - start).count());
      if (frame == Warmup + Samples) {
        constexpr std::array names{"layout and input", "begin and draw", "whole frame including presentation"};
        for (size_t i = 0; i < times.size(); ++i) {
          auto& values = times[i];
          std::ranges::sort(values);
          std::println("{} in us  median {:.1f}  p95 {:.1f}  p99 {:.1f}  worst {:.1f}", names[i], values[500], values[949], values[989], values.back());
        }
        std::println("Frames over 100 us  {} / {}", std::ranges::count_if(times.back(), [](double time) { return time > 100; }), Samples);
        break;
      }
    }
    if (!capture.empty())
      return snapshot(window, capture) ? 0 : 1;
  } while (!smoke && window.isNativeWindow() && window.isOpen());
  return editor.isValid() ? 0 : 1;
}
