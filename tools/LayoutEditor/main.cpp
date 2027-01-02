#include "glacier/core/Application.hpp"
#include "glacier/core/CommandLineParser.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/widgets/windows/DesignerWindow.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <print>

namespace {

constexpr auto gkExample = R"([
  {"text":"Workspace","translatable":true},
  {"type":"LineEdit","id":"name","placeholder":"Project name","translatable":true},
  {"type":"CheckBox","id":"autosave","text":"Save automatically","translatable":true},
  {"type":"PushButton","text":"Create workspace","translatable":true,"action":"create"}
])";

bool snapshot(glacier::render::RenderWindow& window, const std::filesystem::path& file) {
  std::vector<uint8_t> pixels;
  uint32_t width{};
  uint32_t height{};
  if (!window.readPixelsRGBA8(pixels, width, height)) {
    return false;
  }

  std::ofstream output(file, std::ios::binary);
  output << "P6\n" << width << ' ' << height << "\n255\n";
  for (size_t i = 0; i + 3 < pixels.size(); i += 4) {
    output.write(reinterpret_cast<const char*>(pixels.data() + i), 3);
  }

  output.close();
  return output.good();
}

} // namespace

int main(int argc, char** argv) {
  glacier::CommandLineParser cli("glacier_editor [options] [layout.json | resources.grc]");
  cli.add({"--help-page", "Add a Markdown file to Help (repeatable)", "FILE", true});
  cli.add({"--widget", "Register a custom widget descriptor (repeatable)", "FILE", true});
  cli.add({"--preview", "Start in preview mode", "", false, "mode"});
  cli.add({"--connections", "Edit signal connections", "", false, "mode"});
  cli.add({"--buddies", "Edit label buddies", "", false, "mode"});
  cli.add({"--tab-order", "Edit keyboard focus order", "", false, "mode"});
  cli.add({"--snapshot", "Write a PPM image and exit", "FILE"});
  cli.add({"--smoke", "Run a short headless check"});
  cli.add({"--profile", "Measure rendering performance"});
  if (!cli.parse(argc, argv)) {
    std::cerr << cli.error() << "\nTry --help for usage.\n";
    return 2;
  }

  if (cli.has("--help")) {
    std::cout << cli.help();
    return 0;
  }

  std::filesystem::path file = cli.positional();
  std::filesystem::path capture = cli.value("--snapshot");
  std::vector<std::filesystem::path> widgetFiles;
  for (const auto& path : cli.values("--widget")) {
    widgetFiles.emplace_back(path);
  }

  const bool profile = cli.has("--profile");
  const bool smoke = cli.has("--smoke");
  bool design = !cli.has("--preview");
  bool connect = cli.has("--connections");
  if (profile && (smoke || !capture.empty())) {
    std::cerr << "--profile cannot be combined with --smoke or --snapshot\n";
    return 2;
  }

  glacier::Application app("GlacierUI Layout Editor", {}, "1.0.0", {"glacier-designer"});
  glacier::render::RendererConfig config{.vsync = false, .initialWidth = 1320, .initialHeight = 800, .windowTitle = glacier::tr("GlacierUI Layout Editor")};
#if !GLACIER_WITH_SDL3
#ifdef _WIN32
  config.backend = render::BackendType::Direct3D11;
#else
  if (smoke) {
    config.backend = render::BackendType::Null;
  }
#endif
#endif
  glacier::render::Renderer renderer(config);
  if (!renderer.isValid()) {
    return 1;
  }

  auto& window = renderer.window();
  const auto icon = glacier::Image::loadSVG("assets/icons/designer.svg");
  window.setIcon(icon.isNull() ? glacier::Image::loadPNG("assets/icons/designer.png") : icon);

  glacier::DesignerWindow designer(window);
  for (const auto& name : cli.values("--help-page")) {
    const std::filesystem::path page(name);
    if (!designer.addHelpFile(page.stem().string(), page)) {
      std::cerr << glacier::tr("Cannot open help page or duplicate page ID") << " " << name << "\n";
      return 2;
    }
  }

  auto& editor = designer.editor();
  glacier::DiagnosticBag diagnostics;
  for (const auto& path : widgetFiles) {
    auto name = path.stem();
    if (name.extension() == ".widget") {
      name = name.stem();
    }

    std::ifstream input(path, std::ios::binary);
    std::string json(std::istreambuf_iterator<char>{input}, {});
    if (!input || !editor.preview().registerLayout(name.string(), json, diagnostics)) {
      std::cerr << "Cannot register " << path << " " << diagnostics.lastError() << '\n';
      return 1;
    }
  }

  if (smoke && file.empty()) {
    designer.setDocument(gkExample);
  } else if (!designer.open(file)) {
    std::cerr << "Could not open " << file << '\n';
    return 1;
  }

  editor.setDesignMode(design);
  editor.setConnectionMode(connect);
  if (cli.has("--buddies")) {
    editor.setMode(glacier::LayoutEditor::Mode::Buddies);
  }

  if (cli.has("--tab-order")) {
    editor.setMode(glacier::LayoutEditor::Mode::TabOrder);
  }

  using Clock = std::chrono::steady_clock;
  constexpr int Samples = 1000;
  std::array<std::vector<double>, 3> times;
  for (auto& series : times) {
    series.reserve(Samples);
  }

  int frame = 0;
  const auto theme = glacier::Theme::glacier();

  constexpr int Warmup = 60;
  do {
    const auto start = Clock::now();
    if (!designer.update(renderer, theme, capture.empty())) {
      break;
    }

    const auto [ready, drawn] = designer.timing();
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

        std::println("Frames over 100 us  {} / {}",
                     std::ranges::count_if(times.back(),
                                           [](double time) {
                                             return time > 100;
                                           }),
                     Samples);
        break;
      }
    }

    if (!capture.empty()) {
      return snapshot(window, capture) ? 0 : 1;
    }
  } while (!smoke && window.isNativeWindow() && window.isOpen());
  return renderer.isValid() && editor.isValid() ? 0 : 1;
}
