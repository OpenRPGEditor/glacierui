#pragma once

#include "glacier/render/RenderTypes.hpp"
#include "glacier/render/ShaderCompiler.hpp"
#include "render/backends/Graphics.hpp"
#include "ShaderCompiler.hpp"
#include <cstdint>
#include <dxgi1_4.h>
#include <format>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <windows.h>
#include <wrl/client.h>

namespace glacier::render {
using Microsoft::WRL::ComPtr;

struct DirectX : Graphics {
  static std::string failure(HRESULT result, std::string_view operation) {
    return std::format("DirectX {} failed (HRESULT 0x{:08X})", operation, static_cast<unsigned>(result));
  }

  bool check(HRESULT result, std::string_view operation) {
    if (SUCCEEDED(result)) {
      return true;
    }

    error = failure(result, operation);
    return false;
  }

  std::vector<uint8_t> compile(ShaderStage stage, BackendType backend) {
    auto shader = compileShader(uiShaderSource(stage), backend);
    if (!shader) {
      error = std::move(shader.error);
      return {};
    }

    return std::move(shader.bytecode);
  }

  ComPtr<IDXGISwapChain3> chain;
  unsigned width = 0;
  unsigned height = 0;
  bool vsync;

  explicit DirectX(bool sync)
  : vsync(sync) {}

  void setup(Surface& s, IUnknown* device) {
    ComPtr<IDXGIFactory2> factory;
    if (!check(CreateDXGIFactory1(IID_PPV_ARGS(&factory)), "CreateDXGIFactory1")) {
      return;
    }

    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    ComPtr<IDXGISwapChain1> base;
    if (!check(factory->CreateSwapChainForHwnd(device, HWND(s.handle()), &desc, nullptr, nullptr, &base), "CreateSwapChainForHwnd")) {
      return;
    }

    if (!check(base.As(&chain), "As")) {
      return;
    }
  }

  void resize(unsigned w, unsigned h) {
    if (width == w && height == h) {
      return;
    }

    if (!check(chain->ResizeBuffers(2, w, h, DXGI_FORMAT_UNKNOWN, 0), "ResizeBuffers")) {
      return;
    }

    width = w;
    height = h;
  }

  bool setVSync(bool enabled) override {
    vsync = enabled;
    return true;
  }

  void present() override {
    check(chain->Present(vsync, 0), "Present");
  }
};

std::unique_ptr<Graphics> createDX12(Surface&, bool);
} // namespace glacier::render
