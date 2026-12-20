#if GLACIER_WITH_SDL3
#include "SDL3RenderWindow.hpp"
namespace glacier::render::sdl {
PlatformKind detectSDLPlatform() noexcept {
  const char* rawDriver = SDL_GetCurrentVideoDriver();
  if (!rawDriver) {
    return PlatformKind::Unknown;
  }
  const std::string_view driver(rawDriver);
  if (driver == "wayland") {
    return PlatformKind::Wayland;
  }
  if (driver == "x11") {
    return PlatformKind::X11;
  }
  if (driver == "windows") {
    return PlatformKind::Windows;
  }
  if (driver == "cocoa") {
    return PlatformKind::MacOS;
  }
  if (driver == "offscreen" || driver == "dummy") {
    return PlatformKind::Headless;
  }
  return PlatformKind::Unknown;
}

void SDL3SharedState::pumpEvents() {
  SDL_Event ev{};
  while (SDL_PollEvent(&ev)) {
    std::uint32_t targetId = primaryWindowId;
    InputEvent out{};
    switch (ev.type) {
    case SDL_EVENT_QUIT: {
      if (auto it = windowsById.find(primaryWindowId); it != windowsById.end() && it->second) {
        it->second->markClosedFromEvent();
      }
      out.type = InputEventType::Quit;
      out.windowId = primaryWindowId;
      eventQueues[primaryWindowId].push_back(std::move(out));
      break;
    }
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED: {
      targetId = ev.window.windowID;
      if (auto it = windowsById.find(targetId); it != windowsById.end() && it->second) {
        it->second->markClosedFromEvent();
      }
      out.type = InputEventType::Quit;
      out.windowId = targetId;
      eventQueues[targetId].push_back(std::move(out));
      break;
    }
    case SDL_EVENT_WINDOW_FOCUS_LOST: {
      out.type = InputEventType::FocusLost;
      out.windowId = ev.window.windowID;
      eventQueues[out.windowId].push_back(std::move(out));
      break;
    }
    case SDL_EVENT_WINDOW_MOUSE_LEAVE: {
      out.type = InputEventType::MouseLeave;
      out.windowId = ev.window.windowID;
      eventQueues[out.windowId].push_back(std::move(out));
      break;
    }
    case SDL_EVENT_WINDOW_MOVED: {
      targetId = ev.window.windowID;
      out.type = InputEventType::WindowMoved;
      out.windowId = targetId;
      out.x = static_cast<float>(ev.window.data1);
      out.y = static_cast<float>(ev.window.data2);
      eventQueues[targetId].push_back(std::move(out));
      break;
    }
    case SDL_EVENT_WINDOW_RESIZED:
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: {
      targetId = ev.window.windowID;
      auto it = windowsById.find(targetId);
      if (it != windowsById.end() && it->second) {
        it->second->syncMetricsFromEvent();
        const DisplayMetrics& dm = it->second->displayMetrics();
        out.type = InputEventType::Resize;
        out.windowId = targetId;
        out.width = dm.logicalWidth;
        out.height = dm.logicalHeight;
        out.pixelDensity = dm.pixelDensity;
        out.displayScale = dm.displayScale;
        eventQueues[targetId].push_back(std::move(out));
      }
      break;
    }
    case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
    case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED: {
      targetId = ev.window.windowID;
      auto it = windowsById.find(targetId);
      if (it != windowsById.end() && it->second) {
        it->second->syncMetricsFromEvent();
        const DisplayMetrics& dm = it->second->displayMetrics();
        out.type = InputEventType::DpiChanged;
        out.windowId = targetId;
        out.width = dm.logicalWidth;
        out.height = dm.logicalHeight;
        out.pixelDensity = dm.pixelDensity;
        out.displayScale = dm.displayScale;
        eventQueues[targetId].push_back(std::move(out));
      }
      break;
    }
    case SDL_EVENT_MOUSE_MOTION: {
      targetId = ev.motion.windowID;
      Vec2 p{ev.motion.x, ev.motion.y};
      if (auto it = windowsById.find(targetId); it != windowsById.end() && it->second) {
        p = it->second->windowToRenderCoords(ev.motion.x, ev.motion.y);
      }
      out.type = InputEventType::MouseMove;
      out.leftButtonHeld = (ev.motion.state & SDL_BUTTON_LMASK) != 0;
      out.windowId = targetId;
      out.x = p.x;
      out.y = p.y;
      eventQueues[targetId].push_back(std::move(out));
      break;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN: {
      if (ev.button.button == SDL_BUTTON_LEFT && detectSDLPlatform() == PlatformKind::X11) {
        SDL_CaptureMouse(true);
      }
      targetId = ev.button.windowID;
      Vec2 p{ev.button.x, ev.button.y};
      if (auto it = windowsById.find(targetId); it != windowsById.end() && it->second) {
        p = it->second->windowToRenderCoords(ev.button.x, ev.button.y);
      }
      out.type = InputEventType::MouseDown;
      out.clicks = ev.button.clicks;
      out.windowId = targetId;
      out.x = p.x;
      out.y = p.y;
      out.button = static_cast<int>(ev.button.button);
      eventQueues[targetId].push_back(std::move(out));
      break;
    }
    case SDL_EVENT_MOUSE_BUTTON_UP: {
      if (ev.button.button == SDL_BUTTON_LEFT && detectSDLPlatform() == PlatformKind::X11) {
        SDL_CaptureMouse(false);
      }
      targetId = ev.button.windowID;
      Vec2 p{ev.button.x, ev.button.y};
      if (auto it = windowsById.find(targetId); it != windowsById.end() && it->second) {
        p = it->second->windowToRenderCoords(ev.button.x, ev.button.y);
      }
      out.type = InputEventType::MouseUp;
      out.windowId = targetId;
      out.x = p.x;
      out.y = p.y;
      out.button = static_cast<int>(ev.button.button);
      eventQueues[targetId].push_back(std::move(out));
      break;
    }
    case SDL_EVENT_MOUSE_WHEEL: {
      targetId = ev.wheel.windowID;
      out.type = InputEventType::MouseWheel;
      out.windowId = targetId;
      out.x = ev.wheel.x;
      out.y = ev.wheel.y;
      eventQueues[targetId].push_back(std::move(out));
      break;
    }
    case SDL_EVENT_TEXT_INPUT: {
      targetId = ev.text.windowID;
      out.type = InputEventType::TextInput;
      out.windowId = targetId;
      out.text = ev.text.text;
      eventQueues[targetId].push_back(std::move(out));
      break;
    }
    case SDL_EVENT_KEY_DOWN: {
      targetId = ev.key.windowID;
      out.shift = (ev.key.mod & SDL_KMOD_SHIFT) != 0;
      switch (ev.key.key) {
      case SDLK_TAB:
        out.type = InputEventType::KeyTab;
        break;
      case SDLK_LEFT:
        out.type = InputEventType::KeyLeft;
        break;
      case SDLK_RIGHT:
        out.type = InputEventType::KeyRight;
        break;
      case SDLK_SPACE:
        out.type = InputEventType::KeySpace;
        break;
      case SDLK_HOME:
        out.type = InputEventType::KeyHome;
        break;
      case SDLK_END:
        out.type = InputEventType::KeyEnd;
        break;
      case SDLK_F10:
        out.type = InputEventType::KeyMenu;
        break;
      case SDLK_DELETE:
        out.type = InputEventType::KeyDelete;
        break;
      case SDLK_BACKSPACE:
        out.type = InputEventType::KeyBackspace;
        break;
      case SDLK_ESCAPE:
        out.type = InputEventType::KeyEscape;
        break;
      case SDLK_UP:
        out.type = InputEventType::KeyUp;
        break;
      case SDLK_DOWN:
        out.type = InputEventType::KeyDown;
        break;
      case SDLK_RETURN:
      case SDLK_KP_ENTER:
        out.type = InputEventType::KeyEnter;
        break;
      default:
        continue;
      }
      out.windowId = targetId;
      eventQueues[targetId].push_back(std::move(out));
      break;
    }
    default:
      break;
    }
  }
}

} // namespace glacier::render::sdl
#endif
