#pragma once

#include "../Graphics.hpp"
#include "ShaderCache.hpp"
#include "ShaderCompiler.hpp"
#include <array>
#include <d3dcompiler.h>
#include <dxgi1_4.h>
#include <windows.h>
#include <wrl/client.h>

namespace glacier::render {
using Microsoft::WRL::ComPtr;

struct DirectX : Graphics {
  bool check(HRESULT result, std::string_view operation) {
    if (SUCCEEDED(result)) {
      return true;
    }

    error = std::format("DirectX {} failed (HRESULT 0x{:08X})", operation, static_cast<unsigned>(result));
    return false;
  }

  ComPtr<ID3DBlob> compile(ShaderStageKind stage, const char* profile) {
    const auto shader = compileShader(stage, ShaderTarget::DirectX);
    if (!shader.error.empty()) {
      error = shader.error;
      return {};
    }

    const auto* source = shader.source.c_str();
    ComPtr<ID3DBlob> blob;
    ComPtr<ID3DBlob> errors;
    ShaderCache cache(profile, source);
    auto bytes = cache.load();
    if (!bytes.empty() && SUCCEEDED(D3DCreateBlob(bytes.size(), &blob))) {
      memcpy(blob->GetBufferPointer(), bytes.data(), bytes.size());
      return blob;
    }

    auto hr = D3DCompile(source, strlen(source), nullptr, nullptr, nullptr, "main", profile, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &blob, &errors);
    if (!check(hr, "D3DCompile")) {
      if (errors) {
        error += std::format(": {}", static_cast<const char*>(errors->GetBufferPointer()));
      }

      return {};
    }

    cache.store({static_cast<const uint8_t*>(blob->GetBufferPointer()), blob->GetBufferSize()});
    return blob;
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
