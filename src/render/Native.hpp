#pragma once
#include "backends/Graphics.hpp"

namespace glacier::render {
std::unique_ptr<RenderDevice> createNativeDevice(const RendererConfig&);
#ifdef GLACIER_HAVE_VULKAN
bool presentationPending(const RenderWindow& target);
bool submitPresentation(RenderWindow& target);
#endif
} // namespace glacier::render
