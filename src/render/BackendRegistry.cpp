#include "glacier/render/BackendRegistry.hpp"
#include "glacier/core/DiagnosticBag.hpp"
#include "glacier/render/backends/null/NullBackend.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "Native.hpp"

#include <algorithm>
#include <array>

#ifndef GLACIER_NATIVE
#include "glacier/render/FrameReadback.hpp"
#include <cstdint>
#include <span>
#include <vector>
#endif

namespace glacier::render {
#ifdef GLACIER_NATIVE
namespace {
constexpr std::array gkNativeBackends{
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
#else
bool setFrameReadback(RenderWindow&, FrameReadback) {
  return false;
}

bool updateFrameCapture(RenderWindow&, std::span<const PixelRegion>) {
  return false;
}

bool readLastCaptureRGBA8(const RenderWindow&, std::vector<std::uint8_t>&, std::uint32_t&, std::uint32_t&) {
  return false;
}
#endif

BackendType defaultBackend() noexcept {
#ifdef GLACIER_NATIVE
  return gkNativeBackends.front();
#else
  return BackendType::Unavailable;
#endif
}

BackendRegistry& BackendRegistry::instance() {
  static BackendRegistry registry;
  return registry;
}

BackendRegistry::BackendRegistry() {
  registerBackend(BackendType::Null, "Null", []() {
    return std::make_unique<NullRenderDevice>();
  });
}

void BackendRegistry::registerBackend(BackendType type, std::string name, DeviceFactory factory) {
  if (type == BackendType::Unavailable) {
    return;
  }

  for (auto& entry : m_entries) {
    if (entry.type == type && entry.name == name) {
      entry.factory = std::move(factory);
      return;
    }
  }

  m_entries.push_back(Entry{type, std::move(name), std::move(factory)});
}

std::unique_ptr<RenderDevice> BackendRegistry::createDevice(const RendererConfig& config) const {
  DiagnosticBag diagnostics;
  return createDevice(config, diagnostics);
}

std::unique_ptr<RenderDevice> BackendRegistry::createDevice(const RendererConfig& config, DiagnosticBag& diagnostics) const {
  if (config.backend == BackendType::Unavailable) {
    diagnostics.error("Enable a native graphics API when building GlacierUI or explicitly select a custom or null device.");
    return {};
  }

#ifdef GLACIER_NATIVE
  if (std::ranges::find(gkNativeBackends, config.backend) != gkNativeBackends.end()) {
    return createNativeDevice(config);
  }
#endif
  for (const auto& entry : m_entries) {
    if (entry.type != config.backend || !entry.factory || (config.backend == BackendType::Custom && !config.customBackendName.empty() && entry.name != config.customBackendName)) {
      continue;
    }

    auto device = entry.factory();
    if (!device) {
      diagnostics.error("Render backend {} returned no device", entry.name);
    }

    return device;
  }

  diagnostics.error("Requested render backend is not registered: {}", config.backend == BackendType::Custom ? std::string_view(config.customBackendName) : backendTypeName(config.backend));
  return {};
}

std::vector<std::string> BackendRegistry::registeredBackends() const {
  std::vector<std::string> names;
  names.reserve(m_entries.size());
  for (const auto& entry : m_entries) {
    names.push_back(entry.name);
  }
#ifdef GLACIER_NATIVE
  for (const auto type : gkNativeBackends) {
    names.emplace_back(backendTypeName(type));
  }
#endif
  return names;
}

} // namespace glacier::render
