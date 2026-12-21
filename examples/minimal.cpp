#include "glacier/Glacier.hpp"

int main(int argc, char** argv) {
  using enum glacier::render::InputEventType;

  glacier::Application app("Hello Glacier", {}, "1.0.0", {"glacier-examples"});
  const bool smoke = argc > 1 && std::string_view(argv[1]) == "--smoke";
  glacier::render::RendererConfig config{.initialWidth = 420, .initialHeight = 240};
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
  const auto theme = glacier::Theme::system();

  glacier::Widget panel;
  auto* layout = panel.setLayout<glacier::VBoxLayout>();
  auto* greeting = panel.emplaceChild<glacier::Label>(glacier::tr("Hello, Glacier!"));
  auto* button = panel.emplaceChild<glacier::PushButton>(glacier::tr("Say hello"));
  layout->addStretch(1);
  layout->addWidget(greeting, 0, glacier::Alignment::Center);
  layout->addWidget(button, 0, glacier::Alignment::Center);
  layout->addStretch(1);

  int clicks = 0;
  auto connection = button->clicked.connectScoped([&] {
    greeting->setText(glacier::trFormat("Hello {}", ++clicks));
  });

  glacier::FocusChain focus(panel);
  do {
    const auto& display = window.displayMetrics();
    panel.setGeometry({0, 0, display.logicalViewportWidth(), display.logicalViewportHeight()});
    panel.updateLayout();

    glacier::render::InputEvent event;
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
