#include "glacier/render/BackendRegistry.hpp"

#include <algorithm>
#include <cstdio>

int main(int argc, char** argv) {
  if (argc != 3)
    return 2;
  const auto names = glacier::render::BackendRegistry::instance().registeredBackends();
  const auto matches = [&](std::string_view name, std::string_view enabled) {
    const auto count = std::ranges::count(names, name);
    if (count == (enabled == "ON" ? 1 : 0))
      return true;
    std::fprintf(stderr, "Unexpected registration of %s, configured %s\n", name.data(), enabled.data());
    return false;
  };
  return matches("OpenGL", argv[1]) && matches("Vulkan", argv[2]) ? 0 : 1;
}
