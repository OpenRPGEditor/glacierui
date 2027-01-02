#include "glacier/render/FrameReadback.hpp"
#include "glacier/render/ImageEffect.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "render/backends/Graphics.hpp"
#include "render/backends/vulkan/CaptureRegionsPriv.hpp"
#include "ShaderCache.hpp"
#include "ShaderCompiler.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <format>
#include <map>
#include <memory>
#include <span>
#include <utility>
#include <vector>
// Inspect every fallible operation here. Vulkan-Hpp otherwise asserts on
// failed results when its exception support is disabled.
#ifndef VULKAN_HPP_NO_EXCEPTIONS
#define VULKAN_HPP_NO_EXCEPTIONS
#endif
#define VULKAN_HPP_ASSERT_ON_RESULT(condition) ((void)0)
#include <cstring>
#include <vulkan/vulkan.hpp>
#include <vulkan/vulkan_core.h>

namespace glacier::render {
namespace {
struct Buffer {
  vk::UniqueDeviceMemory memory;
  vk::UniqueBuffer buffer;
  vk::DeviceSize capacity = 0;
};

class Vulkan final : public Graphics {
  vk::UniqueInstance instance;
  vk::UniqueSurfaceKHR surface;
  vk::PhysicalDevice physical;
  vk::UniqueDevice device;
  unsigned family = 0;
  uint64_t pixelRevision{};
  vk::Queue queue;
  vk::UniqueCommandPool pool;
  vk::UniqueCommandBuffer command;
  vk::UniqueSemaphore acquired;
  vk::UniqueFence m_frameFence;
  std::vector<vk::UniqueSemaphore> m_presentReady;
  bool m_inFlight{};
  vk::UniqueDescriptorSetLayout layout;
  vk::UniqueDescriptorPool descriptors;
  vk::DescriptorSet set;
  vk::UniquePipelineLayout pipelineLayout;
  using Pipelines = std::array<vk::UniquePipeline, 5>;
  Pipelines m_pipelines;
  std::vector<unsigned> m_vertexCode;
  std::map<std::weak_ptr<const ImageEffect>, Pipelines, std::owner_less<>> m_effects;
  vk::UniqueSwapchainKHR chain;
  vk::PresentModeKHR presentation = vk::PresentModeKHR::eFifo;
  bool presentationChanged{};
  std::vector<vk::Image> images;
  std::vector<vk::UniqueImageView> views;
  vk::Extent2D extent;
  vk::SurfaceFormatKHR format;

  struct Geometry {
    Buffer vertex;
    Buffer index;
  };

  std::array<Geometry, 2> m_geometry;
  std::size_t m_uploadSlot{};
  Buffer pixels;
  enum class Capture : std::uint8_t {
    Empty,
    Cached,
    Current,
  };

  Buffer capture;
  detail::CaptureRuns m_runs;
  FrameReadback m_policy = FrameReadback::OnDemand;
  Capture m_captured = Capture::Empty;
  bool m_readable{};
  unsigned slot = 0;
  bool pending = false;

  bool check(vk::Result result, std::string_view operation) {
    if (result == vk::Result::eSuccess) {
      return true;
    }

    error = std::format("Vulkan {} failed: {}", operation, vk::to_string(result));
    return false;
  }

  template <typename T>
  bool obtain(T& destination, vk::ResultValue<T> result, std::string_view operation) {
    if (!check(result.result, operation)) {
      return false;
    }

    destination = std::move(result.value);
    return true;
  }

  void allocate(Buffer& b, vk::BufferUsageFlags usage, size_t bytes, const void* data = nullptr) {
    if (!bytes) {
      return;
    }

    if (bytes > b.capacity) {
      if (!obtain(b.buffer, device->createBufferUnique({{}, bytes, usage}), "createBufferUnique")) {
        return;
      }

      auto req = device->getBufferMemoryRequirements(*b.buffer);
      auto props = physical.getMemoryProperties();
      auto flags = vk::MemoryPropertyFlagBits::eHostVisible | vk::MemoryPropertyFlagBits::eHostCoherent;
      unsigned i = 0;
      while (i < props.memoryTypeCount && (!(req.memoryTypeBits & (1u << i)) || (props.memoryTypes[i].propertyFlags & flags) != flags)) {
        ++i;
      }

      if (i == props.memoryTypeCount) {
        error = "Vulkan host memory unavailable";
        return;
      }

      if (!obtain(b.memory, device->allocateMemoryUnique({req.size, i}), "allocateMemoryUnique")) {
        return;
      }

      if (!check(device->bindBufferMemory(*b.buffer, *b.memory, 0), "bindBufferMemory")) {
        return;
      }

      b.capacity = bytes;
    }

    if (data) {
      void* destination{};
      if (!obtain(destination, device->mapMemory(*b.memory, 0, bytes), "mapMemory")) {
        return;
      }

      memcpy(destination, data, bytes);
      device->unmapMemory(*b.memory);
    }
  }

  void releaseCapture() {
    capture.buffer.reset();
    capture.memory.reset();
    capture.capacity = 0;
  }

  void resize(unsigned w, unsigned h) {
    invalidateCapture();
    if (!check(device->waitIdle(), "waitIdle")) {
      return;
    }

    releaseCapture();
    vk::SurfaceCapabilitiesKHR caps;
    if (!obtain(caps, physical.getSurfaceCapabilitiesKHR(*surface), "getSurfaceCapabilitiesKHR")) {
      return;
    }

    extent = caps.currentExtent;
    if (extent.width == UINT32_MAX) {
      extent = vk::Extent2D(util::clamp(w, caps.minImageExtent.width, caps.maxImageExtent.width), util::clamp(h, caps.minImageExtent.height, caps.maxImageExtent.height));
    }

    if (!extent.width || !extent.height) {
      return;
    }

    auto count = caps.minImageCount + 1;
    if (caps.maxImageCount) {
      count = util::min(count, caps.maxImageCount);
    }

    auto usage = vk::ImageUsageFlagBits::eColorAttachment | vk::ImageUsageFlagBits::eTransferSrc;
    if ((caps.supportedUsageFlags & usage) != usage) {
      error = "Swapchain readback unsupported";
      return;
    }

    auto alpha = vk::CompositeAlphaFlagBitsKHR::eOpaque;
    if (!(caps.supportedCompositeAlpha & alpha)) {
      alpha = vk::CompositeAlphaFlagBitsKHR::eInherit;
    }

    views.clear();
    // Captures include pixels covered by other windows. Preserve their contents for readback.
    if (!obtain(chain,
                device->createSwapchainKHRUnique(
                    {{}, *surface, count, format.format, format.colorSpace, extent, 1, usage, vk::SharingMode::eExclusive, {}, caps.currentTransform, alpha, presentation, VK_FALSE, chain.get()}),
                "createSwapchainKHRUnique")) {
      return;
    }

    presentationChanged = false;
    if (!obtain(images, device->getSwapchainImagesKHR(*chain), "getSwapchainImagesKHR")) {
      return;
    }

    // Presentation can still be consuming the semaphore after the render fence signals.
    // Reacquiring the same image guarantees its presentation wait has completed.
    m_presentReady.clear();
    m_presentReady.resize(images.size());
    for (auto& ready : m_presentReady) {
      if (!obtain(ready, device->createSemaphoreUnique({}), "create present semaphore")) {
        return;
      }
    }

    for (auto image : images) {
      vk::UniqueImageView view;
      if (!obtain(view, device->createImageViewUnique({{}, image, vk::ImageViewType::e2D, format.format, {}, {vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1}}), "createImageViewUnique")) {
        return;
      }

      views.push_back(std::move(view));
    }
  }

  void makePipeline() {
    vk::DescriptorSetLayoutBinding binding(0, vk::DescriptorType::eStorageBuffer, 1, vk::ShaderStageFlagBits::eFragment);
    if (!obtain(layout, device->createDescriptorSetLayoutUnique({{}, binding}), "createDescriptorSetLayoutUnique")) {
      return;
    }

    vk::DescriptorPoolSize size(vk::DescriptorType::eStorageBuffer, 1);
    if (!obtain(descriptors, device->createDescriptorPoolUnique({{}, 1, size}), "createDescriptorPoolUnique")) {
      return;
    }

    std::vector<vk::DescriptorSet> sets;
    if (!obtain(sets, device->allocateDescriptorSets({*descriptors, *layout}), "allocateDescriptorSets")) {
      return;
    }

    if (sets.empty()) {
      error = "Vulkan descriptor set unavailable";
      return;
    }

    set = sets.front();
    vk::PushConstantRange range(vk::ShaderStageFlagBits::eFragment, 0, sizeof(TextureInfo));
    if (!obtain(pipelineLayout, device->createPipelineLayoutUnique({{}, *layout, range}), "createPipelineLayoutUnique")) {
      return;
    }

    auto vertex = compileShader(ShaderStageKind::Vertex, ShaderTarget::Vulkan);
    const auto fragment = compileShader(ShaderStageKind::Fragment, ShaderTarget::Vulkan);
    if (!vertex.error.empty() || !fragment.error.empty()) {
      error = vertex.error.empty() ? fragment.error : vertex.error;
      return;
    }

    m_vertexCode = std::move(vertex.spirv);
    buildPipelines(m_pipelines, fragment.spirv);
  }

  void buildPipelines(Pipelines& shaders, std::span<const unsigned> fragment) {
    vk::UniqueShaderModule vs, fs;
    if (!obtain(vs, device->createShaderModuleUnique({{}, m_vertexCode.size() * 4, m_vertexCode.data()}), "createShaderModuleUnique")) {
      return;
    }

    if (!obtain(fs, device->createShaderModuleUnique({{}, fragment.size_bytes(), fragment.data()}), "createShaderModuleUnique")) {
      return;
    }

    vk::PipelineShaderStageCreateInfo stages[] = {{{}, vk::ShaderStageFlagBits::eVertex, *vs, "main"}, {{}, vk::ShaderStageFlagBits::eFragment, *fs, "main"}};
    vk::VertexInputBindingDescription vb(0, sizeof(Vertex2D));
    vk::VertexInputAttributeDescription attrs[] = {{0, 0, vk::Format::eR32G32Sfloat, 0}, {1, 0, vk::Format::eR32G32Sfloat, 8}, {2, 0, vk::Format::eR8G8B8A8Unorm, 16}};
    vk::PipelineVertexInputStateCreateInfo vi({}, vb, attrs);
    vk::PipelineInputAssemblyStateCreateInfo ia({}, vk::PrimitiveTopology::eTriangleList);
    vk::PipelineViewportStateCreateInfo vp({}, 1, nullptr, 1, nullptr);
    vk::PipelineRasterizationStateCreateInfo rs;
    rs.lineWidth = 1;
    vk::PipelineMultisampleStateCreateInfo ms;
    using B = vk::BlendFactor;
    vk::PipelineColorBlendAttachmentState blend(true, B::eSrcAlpha, B::eOneMinusSrcAlpha, vk::BlendOp::eAdd, B::eOne, B::eOneMinusSrcAlpha, vk::BlendOp::eAdd, vk::ColorComponentFlags(15));
    vk::PipelineColorBlendStateCreateInfo cb({}, false, vk::LogicOp::eCopy, blend);
    vk::DynamicState states[] = {vk::DynamicState::eViewport, vk::DynamicState::eScissor};
    vk::PipelineDynamicStateCreateInfo dyn({}, states);
    vk::PipelineRenderingCreateInfo ri(0, format.format);
    vk::GraphicsPipelineCreateInfo info({}, stages, &vi, &ia, nullptr, &vp, &rs, &ms, nullptr, &cb, &dyn, *pipelineLayout);
    info.pNext = &ri;
    auto props = physical.getProperties();
    auto identity = std::format("v2/{}/{}/{}/{}/", props.vendorID, props.deviceID, props.driverVersion, static_cast<int>(format.format));
    identity.append(reinterpret_cast<const char*>(props.pipelineCacheUUID.data()), VK_UUID_SIZE);
    const ShaderCache cache("vulkan", identity, m_vertexCode, fragment);
    const auto bytes = cache.load();

    // A driver can reject an older cache. Pipeline creation also works without one.
    vk::UniquePipelineCache pc;
    if (!bytes.empty()) {
      auto cached = device->createPipelineCacheUnique({{}, bytes.size(), bytes.data()});
      if (cached.result == vk::Result::eSuccess) {
        pc = std::move(cached.value);
      }
    }

    if (!pc) {
      auto fresh = device->createPipelineCacheUnique({});
      if (fresh.result == vk::Result::eSuccess) {
        pc = std::move(fresh.value);
      }
    }

    const auto create = [&](BlendMode mode) {
      return obtain(shaders.at(static_cast<std::size_t>(mode)), device->createGraphicsPipelineUnique(pc.get(), info), "createGraphicsPipelineUnique");
    };
    if (!create(BlendMode::AlphaBlend)) {
      return;
    }

    blend.dstColorBlendFactor = blend.dstAlphaBlendFactor = B::eOne;
    if (!create(BlendMode::Additive)) {
      return;
    }

    blend.srcAlphaBlendFactor = B::eZero;
    blend.colorBlendOp = vk::BlendOp::eReverseSubtract;
    if (!create(BlendMode::Subtractive)) {
      return;
    }

    blend.colorBlendOp = vk::BlendOp::eAdd;
    blend.srcColorBlendFactor = B::eZero;
    blend.dstColorBlendFactor = B::eSrcColor;
    if (!create(BlendMode::Multiply)) {
      return;
    }

    blend.blendEnable = false;
    if (!create(BlendMode::Opaque)) {
      return;
    }

    if (pc) {
      const auto updated = device->getPipelineCacheData(*pc);
      if (updated.result == vk::Result::eSuccess && updated.value != bytes) {
        cache.store(updated.value);
      }
    }
  }

  vk::Pipeline pipelineFor(const Batch& batch) {
    const auto index = static_cast<std::size_t>(batch.blend);
    if (!batch.effect) {
      return m_pipelines.at(index).get();
    }

    const auto [entry, inserted] = m_effects.try_emplace(batch.effect);
    if (inserted) {
      buildPipelines(entry->second, batch.effect->binary().spirv);
      if (!error.empty()) {
        batch.effect->setError(std::exchange(error, {}));
        entry->second = {};
      }
    }

    const auto& selected = entry->second.at(index);
    return selected ? selected.get() : m_pipelines.at(index).get();
  }

  using Layout = vk::ImageLayout;
  using Access = vk::AccessFlagBits;
  using Stage = vk::PipelineStageFlagBits;

  void transition(Layout from, Layout to, vk::AccessFlags src, vk::AccessFlags dst, Stage before, Stage after) {
    const vk::ImageMemoryBarrier barrier(src, dst, from, to, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, images.at(slot), {vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1});
    command->pipelineBarrier(before, after, {}, {}, {}, barrier);
  }

  bool finishFrame() {
    if (!m_inFlight) {
      return true;
    }

    if (!check(device->waitForFences(*m_frameFence, VK_TRUE, UINT64_MAX), "wait for frame")) {
      return false;
    }

    m_inFlight = false;
    return true;
  }

  [[nodiscard]] std::size_t frameBytes() const {
    return static_cast<std::size_t>(extent.width) * extent.height * 4;
  }

  bool prepareCapture(Buffer& target, std::size_t bytes) {
    allocate(target, vk::BufferUsageFlagBits::eTransferDst, bytes);
    return error.empty();
  }

  bool cacheRegions(const Buffer& target, std::span<const vk::BufferImageCopy> copies, std::size_t bytes) {
    void* source{};
    if (!obtain(source, device->mapMemory(*target.memory, 0, bytes), "map capture regions")) {
      return false;
    }

    const std::span pixels(static_cast<const std::uint8_t*>(source), bytes);
    for (const auto& copy : copies) {
      const auto left = static_cast<std::size_t>(copy.imageOffset.x);
      const auto top = static_cast<std::size_t>(copy.imageOffset.y);
      const auto stride = static_cast<std::size_t>(copy.imageExtent.width) * 4;
      for (std::size_t row = 0; row < copy.imageExtent.height; ++row) {
        m_runs.write((((top + row) * extent.width) + left) * 4, pixels.subspan(copy.bufferOffset + (row * stride), stride));
      }
    }

    device->unmapMemory(*target.memory);
    return true;
  }

  [[nodiscard]] vk::BufferImageCopy fullFrame() const {
    return {0, 0, 0, {vk::ImageAspectFlagBits::eColor, 0, 0, 1}, {}, {extent.width, extent.height, 1}};
  }

  void recordCapture(const Buffer& target, Layout from, vk::ArrayProxy<const vk::BufferImageCopy> regions) {
    transition(from, Layout::eTransferSrcOptimal, Access::eColorAttachmentWrite, Access::eTransferRead, Stage::eColorAttachmentOutput, Stage::eTransfer);
    command->copyImageToBuffer(images.at(slot), Layout::eTransferSrcOptimal, *target.buffer, regions);
    const vk::MemoryBarrier host(Access::eTransferWrite, Access::eHostRead);
    command->pipelineBarrier(Stage::eTransfer, Stage::eHost, {}, host, {}, {});
    transition(Layout::eTransferSrcOptimal, Layout::ePresentSrcKHR, Access::eTransferRead, {}, Stage::eTransfer, Stage::eBottomOfPipe);
  }

  bool capturePending(Buffer& target, std::span<const PixelRegion> regions, bool screenshot) {
    if (!pending || !m_readable || !error.empty()) {
      return false;
    }

    if (m_captured == Capture::Current) {
      return true;
    }

    // A previous full capture already has a destination for every pixel.
    const bool packed = !screenshot && (m_captured == Capture::Empty || !m_runs.empty());
    std::size_t bytes = packed ? 0 : frameBytes();
    std::vector<vk::BufferImageCopy> copies;
    if (screenshot) {
      copies.push_back(fullFrame());
    } else {
      for (const auto& region : detail::captureRegions(regions, extent.width, extent.height)) {
        const auto left = static_cast<std::uint32_t>(region.x);
        const auto top = static_cast<std::uint32_t>(region.y);
        const vk::DeviceSize offset = packed ? bytes : ((static_cast<vk::DeviceSize>(top) * extent.width) + left) * 4;
        const vk::Extent3D size(static_cast<std::uint32_t>(region.width), static_cast<std::uint32_t>(region.height), 1);
        if (packed) {
          bytes += static_cast<std::size_t>(size.width) * size.height * 4;
        }

        copies.emplace_back(offset, packed ? 0U : extent.width, 0, vk::ImageSubresourceLayers(vk::ImageAspectFlagBits::eColor, 0, 0, 1), vk::Offset3D(region.x, region.y, 0), size);
      }
    }

    if (copies.empty()) {
      return true;
    }

    const auto& size = copies.front().imageExtent;
    const bool complete = copies.size() == 1 && size.width == extent.width && size.height == extent.height;

    // The draw consumed the acquire semaphore. Wait only before reusing its command buffer.
    if (!finishFrame() || !prepareCapture(target, bytes) || !check(command->begin({vk::CommandBufferUsageFlagBits::eOneTimeSubmit}), "begin capture")) {
      return false;
    }

    recordCapture(target, Layout::ePresentSrcKHR, copies);
    if (!check(command->end(), "end capture") || !check(queue.submit(vk::SubmitInfo({}, {}, *command, {})), "submit capture") || !check(queue.waitIdle(), "wait for capture")) {
      invalidateCapture();
      return false;
    }

    if (!screenshot) {
      if (complete) {
        m_runs.clear();
      } else if (packed && !cacheRegions(target, copies, bytes)) {
        invalidateCapture();
        return false;
      }

      m_captured = complete ? Capture::Current : Capture::Cached;
    }

    return true;
  }

public:
  explicit Vulkan(Surface& s) {
    vk::ApplicationInfo app("GlacierUI", 1, nullptr, 0, VK_API_VERSION_1_3);
    auto ext = s.extensions();
    if (ext.empty()) {
      error = s.error.empty() ? "Vulkan surface extensions unavailable" : s.error;
      return;
    }

    if (!obtain(instance, vk::createInstanceUnique({{}, &app, {}, ext}), "createInstanceUnique")) {
      return;
    }

    surface = vk::UniqueSurfaceKHR(VkSurfaceKHR(s.createSurface(VkInstance(*instance))), *instance);
    if (!surface) {
      error = s.error.empty() ? "Vulkan surface creation failed" : s.error;
      return;
    }

    std::vector<vk::PhysicalDevice> devices;
    if (!obtain(devices, instance->enumeratePhysicalDevices(), "enumeratePhysicalDevices")) {
      return;
    }

    for (auto p : devices) {
      if (p.getProperties().apiVersion < VK_API_VERSION_1_3) {
        continue;
      }

      auto families = p.getQueueFamilyProperties();
      for (unsigned i = 0; i < families.size(); i++) {
        if (!(families[i].queueFlags & vk::QueueFlagBits::eGraphics)) {
          continue;
        }

        vk::Bool32 supported{};
        if (!obtain(supported, p.getSurfaceSupportKHR(i, *surface), "getSurfaceSupportKHR")) {
          return;
        }

        if (supported) {
          physical = p;
          family = i;
          break;
        }
      }

      if (physical) {
        break;
      }
    }

    if (!physical) {
      error = "No Vulkan 1.3 graphics/presentation queue";
      return;
    }

    float priority = 1;
    vk::DeviceQueueCreateInfo q({}, family, priority);
    const char* swap = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
    vk::PhysicalDeviceDynamicRenderingFeatures features(true);
    vk::DeviceCreateInfo info({}, q, {}, swap);
    info.pNext = &features;
    if (!obtain(device, physical.createDeviceUnique(info), "createDeviceUnique")) {
      return;
    }

    queue = device->getQueue(family, 0);
    if (!obtain(pool, device->createCommandPoolUnique({vk::CommandPoolCreateFlagBits::eResetCommandBuffer, family}), "createCommandPoolUnique")) {
      return;
    }

    std::vector<vk::UniqueCommandBuffer> commands;
    if (!obtain(commands, device->allocateCommandBuffersUnique({*pool, vk::CommandBufferLevel::ePrimary, 1}), "allocateCommandBuffersUnique")) {
      return;
    }

    if (commands.empty()) {
      error = "Vulkan command buffer unavailable";
      return;
    }

    command = std::move(commands.front());
    if (!obtain(m_frameFence, device->createFenceUnique({}), "create frame fence")) {
      return;
    }

    if (!obtain(acquired, device->createSemaphoreUnique({}), "createSemaphoreUnique")) {
      return;
    }

    std::vector<vk::SurfaceFormatKHR> formats;
    if (!obtain(formats, physical.getSurfaceFormatsKHR(*surface), "getSurfaceFormatsKHR")) {
      return;
    }

    for (auto f : formats) {
      if (f.format == vk::Format::eB8G8R8A8Unorm || f.format == vk::Format::eR8G8B8A8Unorm) {
        format = f;
        break;
      }
    }

    if (format.format == vk::Format::eUndefined) {
      error = "Vulkan RGBA8 surface unavailable";
      return;
    }

    makePipeline();
  }

  ~Vulkan() {
    if (device) {
      vkDeviceWaitIdle(VkDevice(*device));
    }
  }

  bool setVSync(bool enabled) override {
    auto next = vk::PresentModeKHR::eFifo;
    if (!enabled) {
      std::vector<vk::PresentModeKHR> modes;
      if (!obtain(modes, physical.getSurfacePresentModesKHR(*surface), "query presentation modes")) {
        return false;
      }

      if (std::ranges::find(modes, vk::PresentModeKHR::eImmediate) != modes.end()) {
        next = vk::PresentModeKHR::eImmediate;
      } else if (std::ranges::find(modes, vk::PresentModeKHR::eMailbox) != modes.end()) {
        next = vk::PresentModeKHR::eMailbox;
      } else {
        return false;
      }
    }

    if (next != presentation) {
      presentation = next;
      presentationChanged = true;
    }

    return true;
  }

  void render(const Frame& f, unsigned w, unsigned h) override {
    if (pending) {
      present();
    }

    m_readable = false;
    if (m_captured == Capture::Current) {
      m_captured = Capture::Cached;
    }

    if (!error.empty()) {
      return;
    }

    // Upload into the idle pair while the GPU reads the previous one. The
    // command buffer, acquire semaphore and texture storage still share a fence.
    auto& [vertex, index] = m_geometry.at(m_uploadSlot);
    allocate(vertex, vk::BufferUsageFlagBits::eVertexBuffer, f.vertices.size() * sizeof(Vertex2D), f.vertices.data());
    if (!error.empty()) {
      return;
    }

    allocate(index, vk::BufferUsageFlagBits::eIndexBuffer, f.indices.size(), f.indices.data());
    if (!error.empty()) {
      return;
    }

    if (!finishFrame()) {
      return;
    }

    // The previous submission may still reference an effect until its fence signals.
    std::erase_if(m_effects, [](const auto& entry) {
      return entry.first.expired();
    });

    if (presentationChanged || !chain || extent.width != w || extent.height != h) {
      resize(w, h);
    }

    if (!extent.width || !extent.height) {
      return;
    }

    if (!error.empty()) {
      return;
    }

    auto r = device->acquireNextImageKHR(*chain, UINT64_MAX, *acquired, {}, &slot);
    if (r == vk::Result::eErrorOutOfDateKHR) {
      resize(w, h);
      return;
    }

    if (r != vk::Result::eSuccess && r != vk::Result::eSuboptimalKHR) {
      error = "Vulkan acquire failed";
      return;
    }

    if (f.pixelRevision != pixelRevision || !pixels.buffer) {
      allocate(pixels, vk::BufferUsageFlagBits::eStorageBuffer, f.pixels.size() * 4, f.pixels.data());
      if (!error.empty()) {
        return;
      }
    }

    pixelRevision = f.pixelRevision;
    if (m_policy == FrameReadback::Retained && !prepareCapture(capture, frameBytes())) {
      return;
    }

    vk::DescriptorBufferInfo db(*pixels.buffer, 0, f.pixels.size() * 4);
    device->updateDescriptorSets(vk::WriteDescriptorSet(set, 0, 0, vk::DescriptorType::eStorageBuffer, {}, db), {});
    auto c = *command;
    if (!check(c.begin({vk::CommandBufferUsageFlagBits::eOneTimeSubmit}), "begin")) {
      return;
    }

    transition(Layout::eUndefined, Layout::eColorAttachmentOptimal, {}, Access::eColorAttachmentWrite, Stage::eTopOfPipe, Stage::eColorAttachmentOutput);
    vk::RenderingAttachmentInfo color(*views.at(slot), Layout::eColorAttachmentOptimal);
    color.loadOp = vk::AttachmentLoadOp::eClear;
    color.storeOp = vk::AttachmentStoreOp::eStore;
    color.clearValue.color = vk::ClearColorValue(std::array<float, 4>{f.clear.r, f.clear.g, f.clear.b, f.clear.a});
    c.beginRendering({{}, {{0, 0}, extent}, 1, 0, color});
    if (!f.batches.empty()) {
      c.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, *pipelineLayout, 0, set, {});
      c.bindVertexBuffers(0, *vertex.buffer, vk::DeviceSize(0));
      c.bindIndexBuffer(*index.buffer, 0, vk::IndexType::eUint32);
      c.setViewport(0, vk::Viewport(0, float(h), float(w), -float(h), 0, 1));
      vk::Pipeline current;
      for (const auto& batch : f.batches) {
        const auto next = pipelineFor(batch);
        if (next != current) {
          c.bindPipeline(vk::PipelineBindPoint::eGraphics, next);
          current = next;
        }

        c.setScissor(0, vk::Rect2D({batch.x, batch.y}, {static_cast<unsigned>(batch.w), static_cast<unsigned>(batch.h)}));
        const auto& texture = batch.texture;
        c.pushConstants(*pipelineLayout, vk::ShaderStageFlagBits::eFragment, 0, sizeof(texture), &texture);
        c.drawIndexed(batch.count, 1, batch.first, 0, 0);
      }
    }

    c.endRendering();
    if (m_policy == FrameReadback::Retained) {
      recordCapture(capture, Layout::eColorAttachmentOptimal, fullFrame());
    } else {
      transition(Layout::eColorAttachmentOptimal, Layout::ePresentSrcKHR, Access::eColorAttachmentWrite, {}, Stage::eColorAttachmentOutput, Stage::eBottomOfPipe);
    }

    if (!check(c.end(), "end")) {
      return;
    }

    const vk::PipelineStageFlags wait = Stage::eColorAttachmentOutput;
    if (!check(device->resetFences(*m_frameFence), "reset frame fence") || !check(queue.submit(vk::SubmitInfo(*acquired, wait, c, *m_presentReady.at(slot)), *m_frameFence), "submit")) {
      return;
    }

    m_uploadSlot = (m_uploadSlot + 1) % m_geometry.size();
    m_inFlight = true;
    pending = true;
    m_readable = extent.width == w && extent.height == h;
    if (m_policy == FrameReadback::Retained) {
      m_captured = Capture::Current;
    }
  }

  void present() override {
    if (!pending) {
      return;
    }

    pending = false;
    const vk::PresentInfoKHR info(*m_presentReady.at(slot), *chain, slot);
    auto r = queue.presentKHR(&info);
    if (r == vk::Result::eErrorOutOfDateKHR || r == vk::Result::eSuboptimalKHR) {
      invalidateCapture();
      extent.width = 0;
    } else if (r != vk::Result::eSuccess) {
      error = "Vulkan present failed";
      return;
    }
  }

  bool setFrameReadback(FrameReadback next) override {
    if (m_policy != next) {
      if (capture.memory && !finishFrame()) {
        return false;
      }

      releaseCapture();
      m_policy = next;
      m_runs.clear();
      m_captured = Capture::Empty;
    }

    return true;
  }

  void invalidateCapture() override {
    m_readable = false;
    m_runs.clear();
    m_captured = Capture::Empty;
  }

  bool updateFrameCapture(std::span<const PixelRegion> regions) override {
    return capturePending(capture, regions, false);
  }

  bool read(std::vector<std::uint8_t>& pixelsOut) override {
    if (m_captured != Capture::Current) {
      Buffer screenshot;
      return capturePending(screenshot, {}, true) && copyPixels(screenshot, pixelsOut);
    }

    return readLastCapture(pixelsOut);
  }

  bool readLastCapture(std::vector<std::uint8_t>& output) override {
    if (!m_readable || m_captured == Capture::Empty || !capture.memory || !error.empty()) {
      return false;
    }

    if (m_captured == Capture::Current && !finishFrame()) {
      return false;
    }

    if (!m_runs.empty()) {
      m_runs.read(output, frameBytes());
      convertChannels(output);
      return true;
    }

    return copyPixels(capture, output);
  }

private:
  bool copyPixels(const Buffer& target, std::vector<std::uint8_t>& output) {
    output.resize(static_cast<std::size_t>(extent.width) * extent.height * 4);
    void* source{};
    if (!obtain(source, device->mapMemory(*target.memory, 0, output.size()), "map readback")) {
      return false;
    }

    memcpy(output.data(), source, output.size());
    device->unmapMemory(*target.memory);
    convertChannels(output);
    return true;
  }

  void convertChannels(std::vector<std::uint8_t>& output) const {
    if (format.format == vk::Format::eB8G8R8A8Unorm) {
      for (size_t i = 0; i < output.size(); i += 4) {
        std::swap(output.at(i), output.at(i + 2));
      }
    }
  }
};
} // namespace

std::unique_ptr<Graphics> createVulkan(Surface& s) {
  return std::make_unique<Vulkan>(s);
}
} // namespace glacier::render
