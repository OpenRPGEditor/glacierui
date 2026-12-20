#include "../Graphics.hpp"
#include "ShaderCache.hpp"
#include "ShaderCompiler.hpp"
#include <algorithm>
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

  void allocate(Buffer& b, vk::BufferUsageFlags usage, size_t bytes, const void* data = nullptr) {
    if (!bytes) {
      return;
    }
    if (bytes > b.capacity) {
      b.buffer = device->createBufferUnique({{}, bytes, usage});
      auto req = device->getBufferMemoryRequirements(*b.buffer);
      auto props = physical.getMemoryProperties();
      auto flags = vk::MemoryPropertyFlagBits::eHostVisible | vk::MemoryPropertyFlagBits::eHostCoherent;
      unsigned i = 0;
      while (i < props.memoryTypeCount && (!(req.memoryTypeBits & (1u << i)) || (props.memoryTypes[i].propertyFlags & flags) != flags)) {
        ++i;
      }
      if (i == props.memoryTypeCount) {
        throw std::runtime_error("Vulkan host memory unavailable");
      }
      b.memory = device->allocateMemoryUnique({req.size, i});
      device->bindBufferMemory(*b.buffer, *b.memory, 0);
      b.capacity = bytes;
    }
    if (data) {
      memcpy(device->mapMemory(*b.memory, 0, bytes), data, bytes);
      device->unmapMemory(*b.memory);
    }
  }

  void resize(unsigned w, unsigned h) {
    device->waitIdle();
    auto caps = physical.getSurfaceCapabilitiesKHR(*surface);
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
      throw std::runtime_error("Swapchain readback unsupported");
    }
    auto alpha = vk::CompositeAlphaFlagBitsKHR::eOpaque;
    if (!(caps.supportedCompositeAlpha & alpha)) {
      alpha = vk::CompositeAlphaFlagBitsKHR::eInherit;
    }
    views.clear();
    chain = device->createSwapchainKHRUnique(
        {{}, *surface, count, format.format, format.colorSpace, extent, 1, usage, vk::SharingMode::eExclusive, {}, caps.currentTransform, alpha, presentation, true, chain.get()});
    presentationChanged = false;
    images = device->getSwapchainImagesKHR(*chain);
    for (auto image : images) {
      views.push_back(device->createImageViewUnique({{}, image, vk::ImageViewType::e2D, format.format, {}, {vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1}}));
    }
  }

  void makePipeline() {
    vk::DescriptorSetLayoutBinding binding(0, vk::DescriptorType::eStorageBuffer, 1, vk::ShaderStageFlagBits::eFragment);
    layout = device->createDescriptorSetLayoutUnique({{}, binding});
    vk::DescriptorPoolSize size(vk::DescriptorType::eStorageBuffer, 1);
    descriptors = device->createDescriptorPoolUnique({{}, 1, size});
    set = device->allocateDescriptorSets({*descriptors, *layout}).front();
    vk::PushConstantRange range(vk::ShaderStageFlagBits::eFragment, 0, sizeof(TextureInfo));
    pipelineLayout = device->createPipelineLayoutUnique({{}, *layout, range});
    const auto vertex = compileShader(ShaderStageKind::Vertex, ShaderTarget::Vulkan);
    const auto fragment = compileShader(ShaderStageKind::Fragment, ShaderTarget::Vulkan);
    auto vs = device->createShaderModuleUnique({{}, vertex.spirv.size() * 4, vertex.spirv.data()});
    auto fs = device->createShaderModuleUnique({{}, fragment.spirv.size() * 4, fragment.spirv.data()});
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
    auto pc = device->createPipelineCacheUnique({{}, bytes.size(), bytes.empty() ? nullptr : bytes.data()});
    pipeline = device->createGraphicsPipelineUnique(*pc, info).value;
    blend.dstColorBlendFactor = blend.dstAlphaBlendFactor = B::eOne;
    additive = device->createGraphicsPipelineUnique(*pc, info).value;
    blend.srcAlphaBlendFactor = B::eZero;
    blend.colorBlendOp = vk::BlendOp::eReverseSubtract;
    subtractive = device->createGraphicsPipelineUnique(*pc, info).value;
    blend.colorBlendOp = vk::BlendOp::eAdd;
    blend.srcColorBlendFactor = B::eZero;
    blend.dstColorBlendFactor = B::eSrcColor;
    multiply = device->createGraphicsPipelineUnique(*pc, info).value;
    blend.blendEnable = false;
    opaque = device->createGraphicsPipelineUnique(*pc, info).value;
    auto updated = device->getPipelineCacheData(*pc);
    if (updated != bytes) {
      cache.store(updated);
    }
  }

public:
  explicit Vulkan(Surface& s) {
    vk::ApplicationInfo app("GlacierUI", 1, nullptr, 0, VK_API_VERSION_1_3);
    auto ext = s.extensions();
    instance = vk::createInstanceUnique({{}, &app, {}, ext});
    surface = vk::UniqueSurfaceKHR(VkSurfaceKHR(s.createSurface(VkInstance(*instance))), *instance);
    for (auto p : instance->enumeratePhysicalDevices()) {
      if (p.getProperties().apiVersion < VK_API_VERSION_1_3) {
        continue;
      }
      auto families = p.getQueueFamilyProperties();
      for (unsigned i = 0; i < families.size(); i++) {
        if ((families[i].queueFlags & vk::QueueFlagBits::eGraphics) && p.getSurfaceSupportKHR(i, *surface)) {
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
      throw std::runtime_error("No Vulkan 1.3 graphics/presentation queue");
    }
    float priority = 1;
    vk::DeviceQueueCreateInfo q({}, family, priority);
    const char* swap = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
    vk::PhysicalDeviceDynamicRenderingFeatures features(true);
    vk::DeviceCreateInfo info({}, q, {}, swap);
    info.pNext = &features;
    device = physical.createDeviceUnique(info);
    queue = device->getQueue(family, 0);
    pool = device->createCommandPoolUnique({vk::CommandPoolCreateFlagBits::eResetCommandBuffer, family});
    command = std::move(device->allocateCommandBuffersUnique({*pool, vk::CommandBufferLevel::ePrimary, 1}).front());
    acquired = device->createSemaphoreUnique({});
    for (auto f : physical.getSurfaceFormatsKHR(*surface)) {
      if (f.format == vk::Format::eB8G8R8A8Unorm || f.format == vk::Format::eR8G8B8A8Unorm) {
        format = f;
        break;
      }
    }
    if (format.format == vk::Format::eUndefined) {
      throw std::runtime_error("Vulkan RGBA8 surface unavailable");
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
      const auto modes = physical.getSurfacePresentModesKHR(*surface);
      if (std::ranges::find(modes, vk::PresentModeKHR::eImmediate) != modes.end())
        next = vk::PresentModeKHR::eImmediate;
      else if (std::ranges::find(modes, vk::PresentModeKHR::eMailbox) != modes.end())
        next = vk::PresentModeKHR::eMailbox;
      else
        return false;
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
    if (presentationChanged || !chain || extent.width != w || extent.height != h) {
      resize(w, h);
    }
    if (!extent.width || !extent.height) {
      return;
    }
    auto r = device->acquireNextImageKHR(*chain, UINT64_MAX, *acquired, {}, &slot);
    if (r == vk::Result::eErrorOutOfDateKHR) {
      resize(w, h);
      return;
    }
    if (r != vk::Result::eSuccess && r != vk::Result::eSuboptimalKHR) {
      throw std::runtime_error("Vulkan acquire failed");
    }
    allocate(vertex, vk::BufferUsageFlagBits::eVertexBuffer, f.vertices.size() * sizeof(Vertex2D), f.vertices.data());
    allocate(index, vk::BufferUsageFlagBits::eIndexBuffer, f.indices.size(), f.indices.data());
    if (f.pixelRevision != pixelRevision || !pixels.buffer)
      allocate(pixels, vk::BufferUsageFlagBits::eStorageBuffer, f.pixels.size() * 4, f.pixels.data());
    pixelRevision = f.pixelRevision;
    allocate(capture, vk::BufferUsageFlagBits::eTransferDst, extent.width * extent.height * 4);
    vk::DescriptorBufferInfo db(*pixels.buffer, 0, f.pixels.size() * 4);
    device->updateDescriptorSets(vk::WriteDescriptorSet(set, 0, 0, vk::DescriptorType::eStorageBuffer, {}, db), {});
    auto c = *command;
    c.begin({vk::CommandBufferUsageFlagBits::eOneTimeSubmit});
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
        auto t = f.textures.at(b.texture);
        c.pushConstants(*pipelineLayout, vk::ShaderStageFlagBits::eFragment, 0, sizeof(t), &t);
        c.drawIndexed(b.count, 1, b.first, 0, 0);
      }
    }
    c.endRendering();
    transition(L::eColorAttachmentOptimal, L::eTransferSrcOptimal, A::eColorAttachmentWrite, A::eTransferRead, S::eColorAttachmentOutput, S::eTransfer);
    c.copyImageToBuffer(images[slot], L::eTransferSrcOptimal, *capture.buffer, vk::BufferImageCopy(0, 0, 0, {vk::ImageAspectFlagBits::eColor, 0, 0, 1}, {}, {extent.width, extent.height, 1}));
    transition(L::eTransferSrcOptimal, L::ePresentSrcKHR, A::eTransferRead, {}, S::eTransfer, S::eBottomOfPipe);
    c.end();
    vk::PipelineStageFlags wait = S::eColorAttachmentOutput;
    queue.submit(vk::SubmitInfo(*acquired, wait, c, {}));
    queue.waitIdle();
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
      throw std::runtime_error("Vulkan present failed");
    }
  }

  bool read(std::vector<uint8_t>& p) override {
    if (!capture.memory || !extent.width) {
      return false;
    }
    p.resize(size_t(extent.width) * extent.height * 4);
    memcpy(p.data(), device->mapMemory(*capture.memory, 0, p.size()), p.size());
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

std::unique_ptr<Graphics> createVulkan(Surface& s) { return std::make_unique<Vulkan>(s); }
} // namespace glacier::render
