#pragma once
#include "backends/Graphics.hpp"

namespace glacier::render {
std::unique_ptr<RenderDevice> createNativeDevice(const RendererConfig&);
} // namespace glacier::render
