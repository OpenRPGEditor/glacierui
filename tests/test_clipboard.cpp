#include "glacier/core/ClipboardManager.hpp"
#include "glacier/widgets/input/LineEdit.hpp"
#include "glacier/widgets/input/ScriptEditor.hpp"
#include <cassert>
#include <cstring>
#include <SDL3/SDL.h>

using glacier::ClipboardManager;
using Json = nlohmann::ordered_json;

namespace {
constexpr auto primary = "application/test-Primary";
constexpr auto secondary = "application/test-Secondary";

const void* SDLCALL provide(void*, const char* type, size_t* size) {
  const char* data = std::strcmp(type, primary) == 0 ? "{broken" : "[42]";
  *size = std::strlen(data);
  return data;
}
} // namespace

int main() {
  assert(SDL_Init(SDL_INIT_VIDEO));
  // Never replace a developer's desktop clipboard when running this test.
  assert(std::string_view(SDL_GetCurrentVideoDriver()) == "offscreen");
  auto& clipboard = ClipboardManager::instance();
  const ClipboardManager::Types types{primary, secondary};
  const Json payload = Json::array({{{"code", 5}, {"message", "ආයුබෝවන්"}}});
  assert(clipboard.setJson(types, payload));
  assert(clipboard.has({primary}));
  assert(clipboard.has({secondary}));
  assert(!clipboard.has({"application/test-Other"}));
  assert(clipboard.getJson({secondary}) == payload);
  size_t count = 0;
  auto** formats = SDL_GetClipboardMimeTypes(&count);
  assert(formats && count >= 2 && types[0] == formats[0] && types[1] == formats[1]);
  SDL_free(formats);

  std::string padded("[1]\0\0", 5);
  assert(clipboard.set({primary}, padded));
  assert(clipboard.get(types) == padded);
  assert(!clipboard.has({secondary}));
  assert(clipboard.getJson(types) == Json::array({1}));
  assert(clipboard.set(types, std::string("[]\0junk", 7)));
  assert(!clipboard.getJson(types));
  assert(clipboard.set(types, "{bad"));
  assert(!clipboard.getJson(types));
  const char* names[] = {primary, secondary};
  assert(SDL_SetClipboardData(provide, nullptr, nullptr, names, 2));
  assert(clipboard.getJson(types) == Json::array({42}));
  assert(clipboard.setText("Clipboard • සිංහල"));
  assert(!clipboard.has(types));
  assert(!clipboard.set({}, "bad"));
  assert(!clipboard.set({""}, "bad"));
  assert(!clipboard.setText(std::string("a\0b", 3)));
  assert(clipboard.text() == "Clipboard • සිංහල");
  using enum glacier::render::InputEventType;
  glacier::LineEdit line("Résumé");
  line.setFocused(true);
  assert(line.handleEvent({.type = KeySelectAll}) && line.handleEvent({.type = KeyCut}));
  assert(line.text().empty() && clipboard.text() == "Résumé");
  glacier::ScriptEditor script;
  script.setText("First\r\nSecond");
  script.setFocused(true);
  assert(script.handleEvent({.type = KeySelectAll}) && script.handleEvent({.type = KeyCopy}));
  assert(line.handleEvent({.type = KeyPaste}) && line.text() == "First Second");
  assert(script.handleEvent({.type = KeyPaste}) && script.text() == "First\r\nSecond");
  line.setReadOnly(true);
  assert(line.handleEvent({.type = KeySelectAll}) && line.handleEvent({.type = KeyCopy}));
  assert(line.handleEvent({.type = KeyCut}) && line.text() == "First Second" && clipboard.text() == "First Second");
  SDL_Quit();
}
