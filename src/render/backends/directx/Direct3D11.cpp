#include "DirectX.hpp"
#include "glacier/render/ImageEffect.hpp"
#include "glacier/render/RenderTypes.hpp"
#include "render/backends/Graphics.hpp"
#include <array>
#include <cstdint>
#include <cstring>
#include <d3d11.h>
#include <map>
#include <memory>

namespace glacier::render {
namespace {
struct DX11 final : DirectX {
  ComPtr<ID3D11Device> dev;
  ComPtr<ID3D11DeviceContext> ctx;
  ComPtr<ID3D11VertexShader> vs;
  ComPtr<ID3D11PixelShader> ps;
  std::map<std::weak_ptr<const ImageEffect>, ComPtr<ID3D11PixelShader>, std::owner_less<>> effects;
  ComPtr<ID3D11InputLayout> layout;
  ComPtr<ID3D11BlendState> blend, additive, opaque, subtractive, multiply;
  ComPtr<ID3D11RasterizerState> raster;

  DX11(Surface& s, bool sync)
  : DirectX(sync) {
    if (!check(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &dev, nullptr, &ctx), "D3D11CreateDevice")) {
      return;
    }

    setup(s, dev.Get());
    if (!error.empty()) {
      return;
    }

    const auto vertex = compile(ShaderStage::Vertex, BackendType::Direct3D11);
    if (vertex.empty()) {
      return;
    }

    const auto fragment = compile(ShaderStage::Fragment, BackendType::Direct3D11);
    if (fragment.empty()) {
      return;
    }

    if (!check(dev->CreateVertexShader(vertex.data(), vertex.size(), nullptr, &vs), "CreateVertexShader")) {
      return;
    }

    if (!check(dev->CreatePixelShader(fragment.data(), fragment.size(), nullptr, &ps), "CreatePixelShader")) {
      return;
    }

    D3D11_INPUT_ELEMENT_DESC attrs[] = {{"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0}, {"TEXCOORD", 1, DXGI_FORMAT_R32G32_FLOAT, 0, 8}, {"TEXCOORD", 2, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 16}};
    if (!check(dev->CreateInputLayout(attrs, 3, vertex.data(), vertex.size(), &layout), "CreateInputLayout")) {
      return;
    }

    D3D11_BLEND_DESC b{};
    b.RenderTarget[0] = {TRUE, D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD, D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD, 15};
    if (!check(dev->CreateBlendState(&b, &blend), "CreateBlendState")) {
      return;
    }

    b.RenderTarget[0].DestBlend = b.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
    if (!check(dev->CreateBlendState(&b, &additive), "CreateBlendState")) {
      return;
    }

    b.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ZERO;
    b.RenderTarget[0].BlendOp = D3D11_BLEND_OP_REV_SUBTRACT;
    if (!check(dev->CreateBlendState(&b, &subtractive), "CreateBlendState")) {
      return;
    }

    b.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    b.RenderTarget[0].SrcBlend = D3D11_BLEND_ZERO;
    b.RenderTarget[0].DestBlend = D3D11_BLEND_SRC_COLOR;
    if (!check(dev->CreateBlendState(&b, &multiply), "CreateBlendState")) {
      return;
    }

    b.RenderTarget[0].BlendEnable = FALSE;
    if (!check(dev->CreateBlendState(&b, &opaque), "CreateBlendState")) {
      return;
    }

    D3D11_RASTERIZER_DESC r{};
    r.FillMode = D3D11_FILL_SOLID;
    r.CullMode = D3D11_CULL_NONE;
    r.ScissorEnable = TRUE;
    if (!check(dev->CreateRasterizerState(&r, &raster), "CreateRasterizerState")) {
      return;
    }
  }

  ID3D11PixelShader* shaderFor(const std::shared_ptr<const ImageEffect>& effect) {
    if (!effect) {
      return ps.Get();
    }

    const auto [entry, inserted] = effects.try_emplace(effect);
    if (inserted) {
      const auto& code = effect->binary().bytecode;
      const auto status = dev->CreatePixelShader(code.data(), code.size(), nullptr, entry->second.GetAddressOf());
      if (FAILED(status)) {
        effect->setError(failure(status, "CreatePixelShader"));
        entry->second = ps;
      }
    }

    return entry->second.Get();
  }

  ComPtr<ID3D11Buffer> buffer(UINT flags, size_t size, const void* data) {
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = UINT(size);
    desc.BindFlags = flags;
    if (flags == D3D11_BIND_SHADER_RESOURCE) {
      desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS;
    }

    D3D11_SUBRESOURCE_DATA init{data};
    ComPtr<ID3D11Buffer> result;
    if (!check(dev->CreateBuffer(&desc, &init, &result), "CreateBuffer")) {
      return {};
    }

    return result;
  }

  void render(const Frame& f, unsigned w, unsigned h) override {
    ctx->ClearState();
    std::erase_if(effects, [](const auto& entry) {
      return entry.first.expired();
    });
    resize(w, h);
    if (!error.empty()) {
      return;
    }

    ComPtr<ID3D11Texture2D> back;
    if (!check(chain->GetBuffer(0, IID_PPV_ARGS(&back)), "GetBuffer")) {
      return;
    }

    ComPtr<ID3D11RenderTargetView> target;
    if (!check(dev->CreateRenderTargetView(back.Get(), nullptr, &target), "CreateRenderTargetView")) {
      return;
    }

    ctx->OMSetRenderTargets(1, target.GetAddressOf(), nullptr);
    ctx->ClearRenderTargetView(target.Get(), &f.clear.r);
    if (f.batches.empty()) {
      return;
    }

    auto vb = buffer(D3D11_BIND_VERTEX_BUFFER, f.vertices.size() * sizeof(Vertex2D), f.vertices.data());
    if (!vb) {
      return;
    }

    auto ib = buffer(D3D11_BIND_INDEX_BUFFER, f.indices.size(), f.indices.data());
    if (!ib) {
      return;
    }

    auto tex = buffer(D3D11_BIND_SHADER_RESOURCE, f.pixels.size() * 4, f.pixels.data());
    if (!tex) {
      return;
    }

    D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format = DXGI_FORMAT_R32_TYPELESS;
    srv.ViewDimension = D3D11_SRV_DIMENSION_BUFFEREX;
    srv.BufferEx = {0, UINT(f.pixels.size()), D3D11_BUFFEREX_SRV_FLAG_RAW};
    ComPtr<ID3D11ShaderResourceView> view;
    if (!check(dev->CreateShaderResourceView(tex.Get(), &srv, &view), "CreateShaderResourceView")) {
      return;
    }

    ctx->PSSetShaderResources(0, 1, view.GetAddressOf());
    ctx->IASetInputLayout(layout.Get());
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    UINT stride = sizeof(Vertex2D);
    UINT offset = 0;
    ctx->IASetVertexBuffers(0, 1, vb.GetAddressOf(), &stride, &offset);
    ctx->IASetIndexBuffer(ib.Get(), DXGI_FORMAT_R32_UINT, 0);
    ctx->VSSetShader(vs.Get(), nullptr, 0);
    ctx->PSSetShader(ps.Get(), nullptr, 0);
    ctx->OMSetBlendState(blend.Get(), nullptr, ~0u);
    D3D11_VIEWPORT vp{0, 0, float(w), float(h), 0, 1};
    ctx->RSSetViewports(1, &vp);
    ctx->RSSetState(raster.Get());
    TextureInfo t{};
    auto cb = buffer(D3D11_BIND_CONSTANT_BUFFER, sizeof(t), &t);
    if (!cb) {
      return;
    }

    ctx->PSSetConstantBuffers(0, 1, cb.GetAddressOf());
    const std::array blendStates{opaque.Get(), blend.Get(), additive.Get(), subtractive.Get(), multiply.Get()};
    auto mode = BlendMode::AlphaBlend;
    auto* current = ps.Get();
    for (const auto& b : f.batches) {
      auto* next = shaderFor(b.effect);
      if (current != next) {
        ctx->PSSetShader(next, nullptr, 0);
        current = next;
      }

      if (mode != b.blend) {
        mode = b.blend;
        ctx->OMSetBlendState(blendStates[static_cast<size_t>(mode)], nullptr, ~0u);
      }

      ctx->UpdateSubresource(cb.Get(), 0, nullptr, &b.texture, 0, 0);
      RECT rect{b.x, b.y, b.x + b.w, b.y + b.h};
      ctx->RSSetScissorRects(1, &rect);
      ctx->DrawIndexed(b.count, b.first, 0);
    }
  }

  bool read(std::vector<uint8_t>& pixels) override {
    if (!width || !height) {
      return false;
    }

    ComPtr<ID3D11Texture2D> back;
    if (!check(chain->GetBuffer(0, IID_PPV_ARGS(&back)), "GetBuffer")) {
      return false;
    }

    D3D11_TEXTURE2D_DESC desc;
    back->GetDesc(&desc);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    desc.MiscFlags = 0;
    ComPtr<ID3D11Texture2D> copy;
    if (!check(dev->CreateTexture2D(&desc, nullptr, &copy), "CreateTexture2D")) {
      return false;
    }

    ctx->CopyResource(copy.Get(), back.Get());
    D3D11_MAPPED_SUBRESOURCE mapped;
    if (!check(ctx->Map(copy.Get(), 0, D3D11_MAP_READ, 0, &mapped), "Map")) {
      return false;
    }

    pixels.resize(size_t(width) * height * 4);
    for (UINT y = 0; y < height; y++) {
      memcpy(pixels.data() + width * y * 4, static_cast<uint8_t*>(mapped.pData) + mapped.RowPitch * y, width * 4);
    }

    ctx->Unmap(copy.Get(), 0);
    return true;
  }
};
} // namespace

std::unique_ptr<Graphics> createDX(Surface& s, bool twelve, bool sync) {
  if (twelve) {
    return createDX12(s, sync);
  }

  return std::make_unique<DX11>(s, sync);
}
} // namespace glacier::render
