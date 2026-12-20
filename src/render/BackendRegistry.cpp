#include "glacier/render/BackendRegistry.hpp"
#include "glacier/render/backends/null/NullBackend.hpp"
#include "glacier/render/backends/sdl/SDL3Backend.hpp"
#include "Native.hpp"

#include <algorithm>
#include <stdexcept>

namespace glacier::render {
#ifdef GLACIER_NATIVE
namespace {
constexpr BackendType NativeBackends[] = {
#ifdef GLACIER_HAVE_OPENGL
    BackendType::OpenGL,
#endif
#ifdef GLACIER_HAVE_VULKAN
    BackendType::Vulkan,
#endif
#ifdef _WIN32
    BackendType::Direct3D11,
    BackendType::Direct3D12,
#endif
};
} // namespace
#endif

BackendRegistry& BackendRegistry::instance() {
  static BackendRegistry registry;
  return registry;
}

BackendRegistry::BackendRegistry() {
  registerBackend(BackendType::SDL3, "SDL3", []() { return std::make_unique<SDL3RenderDevice>(); });
  registerBackend(BackendType::Null, "Null", []() { return std::make_unique<NullRenderDevice>(); });
}

void BackendRegistry::registerBackend(BackendType type, std::string name, DeviceFactory factory) {
  for (auto& entry : m_entries) {
    if (entry.type == type && entry.name == name) {
      entry.factory = std::move(factory);
      return;
    }
  }
  m_entries.push_back(Entry{type, std::move(name), std::move(factory)});
}

std::unique_ptr<RenderDevice> BackendRegistry::createDevice(const RendererConfig& config) const {
#ifdef GLACIER_NATIVE
  if (std::ranges::find(NativeBackends, config.backend) != std::end(NativeBackends)) {
    return createNativeDevice(config);
  }
#endif
  if (config.backend == BackendType::Custom && !config.customBackendName.empty()) {
    for (const auto& entry : m_entries) {
      if (entry.name == config.customBackendName && entry.factory) {
        return entry.factory();
      }
    }
    throw std::runtime_error("Requested custom render backend is not registered: " + config.customBackendName);
  }

  for (const auto& entry : m_entries) {
    if (entry.type == config.backend && entry.factory) {
      return entry.factory();
    }
  }

  throw std::runtime_error("Requested render backend is not registered: " + std::string(backendTypeName(config.backend)));
}

std::vector<std::string> BackendRegistry::registeredBackends() const {
  std::vector<std::string> names;
  names.reserve(m_entries.size());
  for (const auto& entry : m_entries) {
    names.push_back(entry.name);
  }
#ifdef GLACIER_NATIVE
  for (const auto type : NativeBackends)
    names.emplace_back(backendTypeName(type));
#endif
  return names;
}

} // namespace glacier::render
