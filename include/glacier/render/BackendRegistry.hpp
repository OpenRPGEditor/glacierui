#pragma once

#include "glacier/render/RenderDevice.hpp"
#include "glacier/render/RenderTypes.hpp"

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace glacier::render {

using DeviceFactory = std::function<std::unique_ptr<RenderDevice>()>;

// Configurable registry allowing built-in or user-supplied GPU backends
// (OpenGL, Vulkan, Direct3D 12, Metal, Null, or custom) to be selected at runtime.
class BackendRegistry {
public:
  static BackendRegistry& instance();

  void registerBackend(BackendType type, std::string name, DeviceFactory factory);
  [[nodiscard]] std::unique_ptr<RenderDevice> createDevice(const RendererConfig& config) const;
  [[nodiscard]] std::unique_ptr<RenderDevice> createDevice(const RendererConfig& config, DiagnosticBag& diagnostics) const;
  [[nodiscard]] std::vector<std::string> registeredBackends() const;

private:
  BackendRegistry();

  struct Entry {
    BackendType type = BackendType::Null;
    std::string name;
    DeviceFactory factory;
  };

  std::vector<Entry> m_entries;
};

} // namespace glacier::render
