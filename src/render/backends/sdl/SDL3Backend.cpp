#include "glacier/render/backends/sdl/SDL3Backend.hpp"

#include "glacier/render/backends/null/NullBackend.hpp"
#include "glacier/util/Utilities.hpp"

#include "Staging.hpp"
#include <utility>

#if GLACIER_WITH_SDL3
#include "../../platform/sdl/SDL3RenderWindow.hpp"
#include "SDL3Resources.hpp"

namespace glacier::render::sdl {
void SDL3SharedState::unregisterRenderer(SDL_Renderer* destroyedRenderer) {
  for (SDL3Texture2D* tex : textures) {
    if (tex) {
      tex->releaseForRenderer(destroyedRenderer);
    }
  }
}

} // namespace glacier::render::sdl
#endif

namespace glacier::render {

#if GLACIER_WITH_SDL3

struct SDL3RenderDevice::Impl {
  sdl::SDL3SharedState state;
  std::vector<SDL_Vertex> vertices;
  bool videoInitialized = false;
};

SDL3RenderDevice::SDL3RenderDevice()
: m_impl(std::make_unique<Impl>()) {
  m_impl->videoInitialized = SDL_InitSubSystem(SDL_INIT_VIDEO);
  if (m_impl->videoInitialized) {
    const SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    SDL_CreateWindowAndRenderer("GlacierUI", 1280, 720, flags, &m_impl->state.window, &m_impl->state.renderer);
  }

  if (m_impl->state.window && m_impl->state.renderer) {
    m_nativeActive = true;
    m_impl->state.primaryWindowId = SDL_GetWindowID(m_impl->state.window);
    m_impl->state.activeRenderer = m_impl->state.renderer;
    SDL_SetRenderDrawBlendMode(m_impl->state.renderer, SDL_BLENDMODE_BLEND);
  } else {
    m_diagnostics.error("SDL3 video initialization failed: {}", SDL_GetError());
    m_fallbackDevice = std::make_unique<NullRenderDevice>();
  }
}

SDL3RenderDevice::~SDL3RenderDevice() {
  if (m_impl) {
    if (m_impl->state.renderer) {
      m_impl->state.unregisterRenderer(m_impl->state.renderer);
      SDL_DestroyRenderer(m_impl->state.renderer);
      m_impl->state.renderer = nullptr;
    }

    if (m_impl->state.window) {
      SDL_DestroyWindow(m_impl->state.window);
      m_impl->state.window = nullptr;
    }

    if (m_impl->videoInitialized) {
      SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }
  }
}

std::unique_ptr<RenderWindow> SDL3RenderDevice::createWindow(const RenderWindowDesc& desc) {
  if (m_fallbackDevice) {
    return {};
  }

  if (!m_impl->state.primaryWindowClaimed) {
    m_impl->state.primaryWindowClaimed = true;
    m_impl->state.activeRenderer = m_impl->state.renderer;
    return std::make_unique<sdl::SDL3RenderWindow>(m_impl->state, m_impl->state.window, m_impl->state.renderer, desc, false);
  }

  SDL_Window* parent = m_impl->state.window;
  SDL_Window* secWindow = nullptr;
  const int w = static_cast<int>(util::max(1u, desc.width));
  const int h = static_cast<int>(util::max(1u, desc.height));
  if (desc.popupMenu) {
    // Match the parent's graphics surface up front. Recreating an already
    // visible popup in SDL_CreateRenderer can generate an immediate focus loss.
    const auto surface = SDL_GetWindowFlags(parent) & (SDL_WINDOW_OPENGL | SDL_WINDOW_VULKAN | SDL_WINDOW_METAL);
    secWindow = SDL_CreatePopupWindow(parent, desc.x, desc.y, w, h, SDL_WINDOW_POPUP_MENU | SDL_WINDOW_HIGH_PIXEL_DENSITY | surface);
  } else {
    const auto props = SDL_CreateProperties();
    if (!props) {
      m_diagnostics.error("SDL3 window properties failed: {}", SDL_GetError());
      return nullptr;
    }

    SDL_SetPointerProperty(props, SDL_PROP_WINDOW_CREATE_PARENT_POINTER, parent);
    SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_UTILITY_BOOLEAN, true);
    SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_BORDERLESS_BOOLEAN, !desc.bordered);
    SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_RESIZABLE_BOOLEAN, true);
    SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_HIGH_PIXEL_DENSITY_BOOLEAN, desc.highDpi);
    SDL_SetStringProperty(props, SDL_PROP_WINDOW_CREATE_TITLE_STRING, desc.title.c_str());
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, w);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, h);
    secWindow = SDL_CreateWindowWithProperties(props);
    SDL_DestroyProperties(props);
  }

  SDL_Renderer* secRenderer = secWindow ? SDL_CreateRenderer(secWindow, nullptr) : nullptr;
  if (!secWindow || !secRenderer) {
    m_diagnostics.error("SDL3 window creation failed: {}", SDL_GetError());
    if (secRenderer) {
      SDL_DestroyRenderer(secRenderer);
    }

    if (secWindow) {
      SDL_DestroyWindow(secWindow);
    }

    return nullptr;
  }

  return std::make_unique<sdl::SDL3RenderWindow>(m_impl->state, secWindow, secRenderer, desc, true);
}

std::unique_ptr<GpuBuffer> SDL3RenderDevice::createBuffer(const BufferDesc& desc) {
  if (m_fallbackDevice) {
    return m_fallbackDevice->createBuffer(desc);
  }

  return StagedBuffer::create(m_impl->state.nextHandle++, desc, m_stats, m_diagnostics);
}

std::unique_ptr<ShaderProgram> SDL3RenderDevice::createShaderProgram(const ShaderProgramDesc& desc) {
  if (m_fallbackDevice) {
    return m_fallbackDevice->createShaderProgram(desc);
  }

  return std::make_unique<sdl::SDL3ShaderProgram>(m_impl->state.nextHandle++, desc);
}

std::unique_ptr<Texture2D> SDL3RenderDevice::createTexture(const TextureDesc& desc) {
  if (m_fallbackDevice) {
    return m_fallbackDevice->createTexture(desc);
  }

  return std::make_unique<sdl::SDL3Texture2D>(m_impl->state, m_impl->state.nextHandle++, desc);
}

std::unique_ptr<RenderPipeline> SDL3RenderDevice::createPipeline(const PipelineDesc& desc) {
  if (m_fallbackDevice) {
    return m_fallbackDevice->createPipeline(desc);
  }

  return std::make_unique<sdl::SDL3Pipeline>(m_impl->state.nextHandle++, desc);
}

void SDL3RenderDevice::drawIndexed(RenderPipeline& pipeline, GpuBuffer& vertexBuffer, GpuBuffer& indexBuffer, Texture2D* texture, const DrawCommand& command) {
  if (m_fallbackDevice) {
    m_fallbackDevice->drawIndexed(pipeline, vertexBuffer, indexBuffer, texture, command);
    m_stats = m_fallbackDevice->stats();
    return;
  }

  if (command.indexCount == 0 || command.clipRect.width <= 0.0f || command.clipRect.height <= 0.0f) {
    return;
  }

  pipeline.bind();

  auto* vb = dynamic_cast<StagedBuffer*>(&vertexBuffer);
  auto* ib = dynamic_cast<StagedBuffer*>(&indexBuffer);
  auto* image = dynamic_cast<sdl::SDL3Texture2D*>(texture);
  if (!vb || !ib || (texture && !image)) {
    m_diagnostics.error("Incompatible SDL draw resources");
    return;
  }

  const auto vBytes = vb->data();
  const auto iBytes = ib->data();
  const auto count = iBytes.size() / sizeof(uint32_t);
  if (command.indexOffset > count || command.indexCount > count - command.indexOffset) {
    m_diagnostics.error("Invalid SDL index range");
    return;
  }

  const Rect flooredClip = util::rectFloor(command.clipRect);
  const SDL_Rect clip{
      static_cast<int>(flooredClip.x),
      static_cast<int>(flooredClip.y),
      static_cast<int>(util::max(1.0f, flooredClip.width)),
      static_cast<int>(util::max(1.0f, flooredClip.height)),
  };

  SDL_Renderer* targetRenderer = m_impl->state.activeRenderer ? m_impl->state.activeRenderer : m_impl->state.renderer;
  SDL_SetRenderClipRect(targetRenderer, &clip);

  const auto* vertices = reinterpret_cast<const Vertex2D*>(vBytes.data());
  auto& sdlVerts = m_impl->vertices;
  sdlVerts.clear();
  sdlVerts.reserve(command.indexCount);
  const auto* indices = reinterpret_cast<const std::uint32_t*>(iBytes.data());
  for (std::uint32_t k = 0; k < command.indexCount; ++k) {
    const auto index = indices[size_t(command.indexOffset) + k];
    if (index >= vBytes.size() / sizeof(Vertex2D)) {
      m_diagnostics.error("Invalid SDL vertex index");
      return;
    }

    const auto& v = vertices[index];
    const Color c = util::unpackColorABGR32(v.colorABGR);
    sdlVerts.push_back(SDL_Vertex{{v.position.x, v.position.y}, {c.r, c.g, c.b, c.a}, {v.uv.x, v.uv.y}});
  }

  // Ensure every secondary native window's SDL_Renderer receives its own synced GPU texture.
  SDL_Texture* nativeTex = image ? image->nativeTextureFor(targetRenderer) : nullptr;
  if (image && !nativeTex) {
    return;
  }

  if (nativeTex) {
    SDL_BlendMode mode = SDL_BLENDMODE_BLEND;
    switch (command.blendMode) {
    case BlendMode::Opaque:
      mode = SDL_BLENDMODE_NONE;
      break;
    case BlendMode::AlphaBlend:
      break;
    case BlendMode::Additive:
      mode = SDL_BLENDMODE_ADD;
      break;
    case BlendMode::Multiply:
      mode = SDL_BLENDMODE_MOD;
      break;
    case BlendMode::Subtractive:
      mode = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_SRC_ALPHA, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_REV_SUBTRACT, SDL_BLENDFACTOR_ZERO, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_REV_SUBTRACT);
      break;
    }

    if (!SDL_SetTextureBlendMode(nativeTex, mode)) {
      return;
    }
  }

  SDL_RenderGeometry(targetRenderer, nativeTex, sdlVerts.data(), static_cast<int>(sdlVerts.size()), nullptr, 0);

  ++m_stats.drawCalls;
  m_stats.indexCount += command.indexCount;
}

#else

struct SDL3RenderDevice::Impl {};

SDL3RenderDevice::SDL3RenderDevice()
: m_nativeActive(false)
, m_fallbackDevice(std::make_unique<NullRenderDevice>())
, m_impl(std::make_unique<Impl>()) {
  m_diagnostics.error("SDL3 backend is disabled");
}

SDL3RenderDevice::~SDL3RenderDevice() = default;

std::unique_ptr<RenderWindow> SDL3RenderDevice::createWindow(const RenderWindowDesc&) {
  return {};
}

std::unique_ptr<GpuBuffer> SDL3RenderDevice::createBuffer(const BufferDesc& desc) {
  return m_fallbackDevice->createBuffer(desc);
}

std::unique_ptr<ShaderProgram> SDL3RenderDevice::createShaderProgram(const ShaderProgramDesc& desc) {
  return m_fallbackDevice->createShaderProgram(desc);
}

std::unique_ptr<Texture2D> SDL3RenderDevice::createTexture(const TextureDesc& desc) {
  return m_fallbackDevice->createTexture(desc);
}

std::unique_ptr<RenderPipeline> SDL3RenderDevice::createPipeline(const PipelineDesc& desc) {
  return m_fallbackDevice->createPipeline(desc);
}

void SDL3RenderDevice::drawIndexed(RenderPipeline& pipeline, GpuBuffer& vertexBuffer, GpuBuffer& indexBuffer, Texture2D* texture, const DrawCommand& command) {
  m_fallbackDevice->drawIndexed(pipeline, vertexBuffer, indexBuffer, texture, command);
  m_stats = m_fallbackDevice->stats();
}

#endif

} // namespace glacier::render
