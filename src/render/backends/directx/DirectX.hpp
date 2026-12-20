#pragma once

#include "../Graphics.hpp"
#include "ShaderCache.hpp"
#include "ShaderCompiler.hpp"
#include <d3dcompiler.h>
#include <dxgi1_4.h>
#include <windows.h>
#include <wrl/client.h>

namespace glacier::render {
using Microsoft::WRL::ComPtr;

inline void check(HRESULT result) {
  if (FAILED(result)) {
    throw std::runtime_error("DirectX HRESULT " + std::to_string(result));
  }
}

inline ComPtr<ID3DBlob> compile(const char* source, const char* profile) {
  ComPtr<ID3DBlob> blob;
  ComPtr<ID3DBlob> errors;
  ShaderCache cache(profile, source);
  auto bytes = cache.load();
  if (!bytes.empty() && SUCCEEDED(D3DCreateBlob(bytes.size(), &blob))) {
    memcpy(blob->GetBufferPointer(), bytes.data(), bytes.size());
    return blob;
  }
  auto hr = D3DCompile(source, strlen(source), nullptr, nullptr, nullptr, "main", profile, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &blob, &errors);
  if (FAILED(hr) && errors) {
    throw std::runtime_error(static_cast<char*>(errors->GetBufferPointer()));
  }
  check(hr);
  cache.store({static_cast<const uint8_t*>(blob->GetBufferPointer()), blob->GetBufferSize()});
  return blob;
}

struct DirectX : Graphics {
  ComPtr<IDXGISwapChain3> chain;
  unsigned width = 0;
  unsigned height = 0;
  bool vsync;

  explicit DirectX(bool sync)
  : vsync(sync) {}

  void setup(Surface& s, IUnknown* device) {
    ComPtr<IDXGIFactory2> factory;
    check(CreateDXGIFactory1(IID_PPV_ARGS(&factory)));
    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    ComPtr<IDXGISwapChain1> base;
    check(factory->CreateSwapChainForHwnd(device, HWND(s.handle()), &desc, nullptr, nullptr, &base));
    check(base.As(&chain));
  }

  void resize(unsigned w, unsigned h) {
    if (width == w && height == h) {
      return;
    }
    check(chain->ResizeBuffers(2, w, h, DXGI_FORMAT_UNKNOWN, 0));
    width = w;
    height = h;
  }

  bool setVSync(bool enabled) override {
    vsync = enabled;
    return true;
  }

  void present() override { check(chain->Present(vsync, 0)); }
};

std::unique_ptr<Graphics> createDX12(Surface&, bool);
} // namespace glacier::render
