#include "glacier/Glacier.hpp"

int main(int argc, char** argv) {
  using namespace glacier;
  using enum render::InputEventType;

  Application app("Hello Glacier");
  const bool smoke = argc > 1 && std::string_view(argv[1]) == "--smoke";
  render::RendererConfig config{.initialWidth = 420, .initialHeight = 240};
#if !GLACIER_WITH_SDL3
#ifdef _WIN32
  config.backend = render::BackendType::Direct3D11;
#else
  if (smoke)
    config.backend = render::BackendType::Null;
#endif
#endif
  render::Renderer renderer(config);
  if (!renderer.isValid())
    return 1;
  auto& window = renderer.window();
  const auto theme = Theme::system();

  Widget panel;
  auto* layout = panel.setLayout<VBoxLayout>();
  auto* greeting = panel.emplaceChild<Label>(tr("Hello, Glacier!"));
  auto* button = panel.emplaceChild<PushButton>(tr("Say hello"));
  layout->addStretch(1);
  layout->addWidget(greeting, 0, Alignment::Center);
  layout->addWidget(button, 0, Alignment::Center);
  layout->addStretch(1);

  int clicks = 0;
  auto connection = button->clicked.connectScoped([&] { greeting->setText(trFormat("Hello {}", ++clicks)); });

  FocusChain focus(panel);
  do {
    const auto& display = window.displayMetrics();
    panel.setGeometry({0, 0, display.logicalViewportWidth(), display.logicalViewportHeight()});
    panel.updateLayout();

    render::InputEvent event;
    while (window.pollEvent(event)) {
      if (event.type == Quit || event.type == KeyEscape) {
        return 0;
      }
      if (focus.handleEvent(renderer, event)) {
        continue;
      }
      const bool inside = button->geometry().contains({event.x, event.y});
      if (event.type == MouseMove) {
        button->setHovered(inside);
      } else if (event.type == MouseDown && event.button == 1) {
        button->setPressed(inside);
      } else if (event.type == MouseUp && event.button == 1) {
        if (inside && button->isPressed()) {
          button->click();
        }
        button->setPressed(false);
      }
    }

    renderer.beginFrame(theme);
    panel.render(renderer, theme);
    renderer.endFrame();
  } while (!smoke && window.isNativeWindow() && window.isOpen());
  return renderer.isValid() ? 0 : 1;
}
