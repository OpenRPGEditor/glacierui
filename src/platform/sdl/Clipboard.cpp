#include "../Clipboard.hpp"
#include <algorithm>
#include <SDL3/SDL.h>

namespace glacier::platform {
namespace {
// The GLFW provider does not initialize SDL's video subsystem. Retain a
// reference for clipboard ownership until shutdown in this case.
bool available() {
  if (SDL_WasInit(SDL_INIT_VIDEO)) {
    return true;
  }

  struct Video {
    bool started = false;

    ~Video() {
      if (started) {
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
      }
    }
  };

  static Video video;
  video.started = SDL_InitSubSystem(SDL_INIT_VIDEO);
  return video.started;
}

const void* SDLCALL provide(void* user, const char*, size_t* size) {
  const auto& bytes = *static_cast<const std::string*>(user);
  *size = bytes.size();
  return bytes.data();
}

void SDLCALL release(void* user) {
  delete static_cast<std::string*>(user);
}
} // namespace

bool Clipboard::set(const Types& types, std::string_view data) {
  if (!available()) {
    return false;
  }

  std::vector<const char*> names;
  for (const auto& type : types) {
    names.push_back(type.c_str());
  }

  // SDL copies the format names and releases the offer when replaced.
  return SDL_SetClipboardData(provide, release, new std::string(data), names.data(), names.size());
}

std::optional<std::string> Clipboard::get(const std::string& type) {
  if (!available() || !SDL_HasClipboardData(type.c_str())) {
    return std::nullopt;
  }

  size_t size = 0;
  auto* bytes = static_cast<char*>(SDL_GetClipboardData(type.c_str(), &size));
  if (!bytes) {
    return std::nullopt;
  }

  std::string data(bytes, size);
  SDL_free(bytes);
  return data;
}

bool Clipboard::has(const Types& types) {
  if (!available()) {
    return false;
  }

  size_t count = 0;
  auto** formats = SDL_GetClipboardMimeTypes(&count);
  if (!formats) {
    return false;
  }

  bool found = false;
  for (size_t i = 0; i < count && !found; ++i) {
    found = std::ranges::find(types, formats[i]) != types.end();
  }

  SDL_free(formats);
  return found;
}

bool Clipboard::setText(std::string_view text) {
  return available() && SDL_SetClipboardText(std::string(text).c_str());
}

std::optional<std::string> Clipboard::text() {
  if (!available() || !SDL_HasClipboardText()) {
    return std::nullopt;
  }

  char* value = SDL_GetClipboardText();
  if (!value) {
    return std::nullopt;
  }

  std::string result(value);
  SDL_free(value);
  return result;
}
} // namespace glacier::platform
