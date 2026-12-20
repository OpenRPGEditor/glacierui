#include "../Graphics.hpp"
#include "ShaderCache.hpp"
#include "ShaderCompiler.hpp"
#include <algorithm>
// Inspect every fallible operation here. Vulkan-Hpp otherwise asserts on
// failed results when its exception support is disabled.
#ifndef VULKAN_HPP_NO_EXCEPTIONS
#define VULKAN_HPP_NO_EXCEPTIONS
#endif
#define VULKAN_HPP_ASSERT_ON_RESULT(condition) ((void)0)
#include <vulkan/vulkan.hpp>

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
  vk::UniqueDescriptorSetLayout layout;
  vk::UniqueDescriptorPool descriptors;
  vk::DescriptorSet set;
  vk::UniquePipelineLayout pipelineLayout;
  vk::UniquePipeline pipeline, additive, opaque, subtractive, multiply;
  vk::UniqueSwapchainKHR chain;
  vk::PresentModeKHR presentation = vk::PresentModeKHR::eFifo;
  bool presentationChanged{};
  std::vector<vk::Image> images;
  std::vector<vk::UniqueImageView> views;
  vk::Extent2D extent;
  vk::SurfaceFormatKHR format;
  Buffer vertex;
  Buffer index;
  Buffer pixels;
  Buffer capture;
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

  void resize(unsigned w, unsigned h) {
    if (!check(device->waitIdle(), "waitIdle")) {
      return;
    }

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
    if (!obtain(chain,
                device->createSwapchainKHRUnique(
                    {{}, *surface, count, format.format, format.colorSpace, extent, 1, usage, vk::SharingMode::eExclusive, {}, caps.currentTransform, alpha, presentation, true, chain.get()}),
                "createSwapchainKHRUnique")) {
      return;
    }

    presentationChanged = false;
    if (!obtain(images, device->getSwapchainImagesKHR(*chain), "getSwapchainImagesKHR")) {
      return;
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

    const auto vertex = compileShader(ShaderStageKind::Vertex, ShaderTarget::Vulkan);
    const auto fragment = compileShader(ShaderStageKind::Fragment, ShaderTarget::Vulkan);
    if (!vertex.error.empty() || !fragment.error.empty()) {
      error = vertex.error.empty() ? fragment.error : vertex.error;
      return;
    }

    vk::UniqueShaderModule vs, fs;
    if (!obtain(vs, device->createShaderModuleUnique({{}, vertex.spirv.size() * 4, vertex.spirv.data()}), "createShaderModuleUnique")) {
      return;
    }

    if (!obtain(fs, device->createShaderModuleUnique({{}, fragment.spirv.size() * 4, fragment.spirv.data()}), "createShaderModuleUnique")) {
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
    std::string identity(props.deviceName.data());
    identity += std::to_string(props.driverVersion);
    identity.append(reinterpret_cast<const char*>(props.pipelineCacheUUID.data()), VK_UUID_SIZE);
    ShaderCache cache("vulkan", identity, vertex.spirv, fragment.spirv);
    auto bytes = cache.load();
    vk::UniquePipelineCache pc;
    if (!obtain(pc, device->createPipelineCacheUnique({{}, bytes.size(), bytes.empty() ? nullptr : bytes.data()}), "createPipelineCacheUnique")) {
      return;
    }

    if (!obtain(pipeline, device->createGraphicsPipelineUnique(*pc, info), "createGraphicsPipelineUnique")) {
      return;
    }

    blend.dstColorBlendFactor = blend.dstAlphaBlendFactor = B::eOne;
    if (!obtain(additive, device->createGraphicsPipelineUnique(*pc, info), "createGraphicsPipelineUnique")) {
      return;
    }

    blend.srcAlphaBlendFactor = B::eZero;
    blend.colorBlendOp = vk::BlendOp::eReverseSubtract;
    if (!obtain(subtractive, device->createGraphicsPipelineUnique(*pc, info), "createGraphicsPipelineUnique")) {
      return;
    }

    blend.colorBlendOp = vk::BlendOp::eAdd;
    blend.srcColorBlendFactor = B::eZero;
    blend.dstColorBlendFactor = B::eSrcColor;
    if (!obtain(multiply, device->createGraphicsPipelineUnique(*pc, info), "createGraphicsPipelineUnique")) {
      return;
    }

    blend.blendEnable = false;
    if (!obtain(opaque, device->createGraphicsPipelineUnique(*pc, info), "createGraphicsPipelineUnique")) {
      return;
    }

    auto updated = device->getPipelineCacheData(*pc);
    if (updated.result == vk::Result::eSuccess && updated.value != bytes) {
      cache.store(updated.value);
    }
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

    if (!error.empty()) {
      return;
    }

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

    allocate(vertex, vk::BufferUsageFlagBits::eVertexBuffer, f.vertices.size() * sizeof(Vertex2D), f.vertices.data());
    if (!error.empty()) {
      return;
    }

    allocate(index, vk::BufferUsageFlagBits::eIndexBuffer, f.indices.size(), f.indices.data());
    if (!error.empty()) {
      return;
    }

    if (f.pixelRevision != pixelRevision || !pixels.buffer) {
      allocate(pixels, vk::BufferUsageFlagBits::eStorageBuffer, f.pixels.size() * 4, f.pixels.data());
      if (!error.empty()) {
        return;
      }
    }

    pixelRevision = f.pixelRevision;
    allocate(capture, vk::BufferUsageFlagBits::eTransferDst, size_t(extent.width) * extent.height * 4);
    if (!error.empty()) {
      return;
    }

    vk::DescriptorBufferInfo db(*pixels.buffer, 0, f.pixels.size() * 4);
    device->updateDescriptorSets(vk::WriteDescriptorSet(set, 0, 0, vk::DescriptorType::eStorageBuffer, {}, db), {});
    auto c = *command;
    if (!check(c.begin({vk::CommandBufferUsageFlagBits::eOneTimeSubmit}), "begin")) {
      return;
    }

    using L = vk::ImageLayout;
    using A = vk::AccessFlagBits;
    using S = vk::PipelineStageFlagBits;
    auto transition = [&](L from, L to, vk::AccessFlags src, vk::AccessFlags dst, S before, S after) {
      vk::ImageMemoryBarrier barrier(src, dst, from, to, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, images[slot], {vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1});
      c.pipelineBarrier(before, after, {}, {}, {}, barrier);
    };

    transition(L::eUndefined, L::eColorAttachmentOptimal, {}, A::eColorAttachmentWrite, S::eTopOfPipe, S::eColorAttachmentOutput);
    vk::RenderingAttachmentInfo color(*views[slot], L::eColorAttachmentOptimal);
    color.loadOp = vk::AttachmentLoadOp::eClear;
    color.storeOp = vk::AttachmentStoreOp::eStore;
    color.clearValue.color = vk::ClearColorValue(std::array<float, 4>{f.clear.r, f.clear.g, f.clear.b, f.clear.a});
    c.beginRendering({{}, {{0, 0}, extent}, 1, 0, color});
    if (!f.batches.empty()) {
      c.bindPipeline(vk::PipelineBindPoint::eGraphics, *pipeline);
      c.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, *pipelineLayout, 0, set, {});
      c.bindVertexBuffers(0, *vertex.buffer, vk::DeviceSize(0));
      c.bindIndexBuffer(*index.buffer, 0, vk::IndexType::eUint32);
      c.setViewport(0, vk::Viewport(0, float(h), float(w), -float(h), 0, 1));
      const std::array blendStates{*opaque, *pipeline, *additive, *subtractive, *multiply};
      auto blend = BlendMode::AlphaBlend;
      for (auto& b : f.batches) {
        if (blend != b.blend) {
          blend = b.blend;
          c.bindPipeline(vk::PipelineBindPoint::eGraphics, blendStates[static_cast<size_t>(blend)]);
        }

        c.setScissor(0, vk::Rect2D({b.x, b.y}, {unsigned(b.w), unsigned(b.h)}));
        const auto& t = b.texture;
        c.pushConstants(*pipelineLayout, vk::ShaderStageFlagBits::eFragment, 0, sizeof(t), &t);
        c.drawIndexed(b.count, 1, b.first, 0, 0);
      }
    }

    c.endRendering();
    transition(L::eColorAttachmentOptimal, L::eTransferSrcOptimal, A::eColorAttachmentWrite, A::eTransferRead, S::eColorAttachmentOutput, S::eTransfer);
    c.copyImageToBuffer(images[slot], L::eTransferSrcOptimal, *capture.buffer, vk::BufferImageCopy(0, 0, 0, {vk::ImageAspectFlagBits::eColor, 0, 0, 1}, {}, {extent.width, extent.height, 1}));
    transition(L::eTransferSrcOptimal, L::ePresentSrcKHR, A::eTransferRead, {}, S::eTransfer, S::eBottomOfPipe);
    if (!check(c.end(), "end")) {
      return;
    }

    vk::PipelineStageFlags wait = S::eColorAttachmentOutput;
    if (!check(queue.submit(vk::SubmitInfo(*acquired, wait, c, {})), "submit")) {
      return;
    }

    if (!check(queue.waitIdle(), "waitIdle")) {
      return;
    }

    pending = true;
  }

  void present() override {
    if (!pending) {
      return;
    }

    pending = false;
    vk::PresentInfoKHR info({}, *chain, slot);
    auto r = queue.presentKHR(&info);
    if (r == vk::Result::eErrorOutOfDateKHR || r == vk::Result::eSuboptimalKHR) {
      extent.width = 0;
    } else if (r != vk::Result::eSuccess) {
      error = "Vulkan present failed";
      return;
    }
  }

  bool read(std::vector<uint8_t>& p) override {
    if (!capture.memory || !extent.width) {
      return false;
    }

    p.resize(size_t(extent.width) * extent.height * 4);
    void* source{};
    if (!obtain(source, device->mapMemory(*capture.memory, 0, p.size()), "map readback")) {
      return false;
    }

    memcpy(p.data(), source, p.size());
    device->unmapMemory(*capture.memory);
    if (format.format == vk::Format::eB8G8R8A8Unorm) {
      for (size_t i = 0; i < p.size(); i += 4) {
        std::swap(p[i], p[i + 2]);
      }
    }

    return true;
  }
};
} // namespace

std::unique_ptr<Graphics> createVulkan(Surface& s) {
  return std::make_unique<Vulkan>(s);
}
} // namespace glacier::render
