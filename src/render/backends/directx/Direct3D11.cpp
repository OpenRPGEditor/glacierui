#include "DirectX.hpp"
#include <d3d11.h>

namespace glacier::render {
namespace {
struct DX11 final : DirectX {
  ComPtr<ID3D11Device> dev;
  ComPtr<ID3D11DeviceContext> ctx;
  ComPtr<ID3D11VertexShader> vs;
  ComPtr<ID3D11PixelShader> ps;
  ComPtr<ID3D11InputLayout> layout;
  ComPtr<ID3D11BlendState> blend, additive, opaque, subtractive, multiply;
  ComPtr<ID3D11RasterizerState> raster;

  DX11(Surface& s, bool sync)
  : DirectX(sync) {
    check(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &dev, nullptr, &ctx));
    setup(s, dev.Get());
    auto v = compile(compileShader(ShaderStageKind::Vertex, ShaderTarget::DirectX).source.c_str(), "vs_5_0");
    auto p = compile(compileShader(ShaderStageKind::Fragment, ShaderTarget::DirectX).source.c_str(), "ps_5_0");
    check(dev->CreateVertexShader(v->GetBufferPointer(), v->GetBufferSize(), nullptr, &vs));
    check(dev->CreatePixelShader(p->GetBufferPointer(), p->GetBufferSize(), nullptr, &ps));
    D3D11_INPUT_ELEMENT_DESC attrs[] = {{"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0}, {"TEXCOORD", 1, DXGI_FORMAT_R32G32_FLOAT, 0, 8}, {"TEXCOORD", 2, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 16}};
    check(dev->CreateInputLayout(attrs, 3, v->GetBufferPointer(), v->GetBufferSize(), &layout));
    D3D11_BLEND_DESC b{};
    b.RenderTarget[0] = {TRUE, D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD, D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD, 15};
    check(dev->CreateBlendState(&b, &blend));
    b.RenderTarget[0].DestBlend = b.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
    check(dev->CreateBlendState(&b, &additive));
    b.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ZERO;
    b.RenderTarget[0].BlendOp = D3D11_BLEND_OP_REV_SUBTRACT;
    check(dev->CreateBlendState(&b, &subtractive));
    b.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    b.RenderTarget[0].SrcBlend = D3D11_BLEND_ZERO;
    b.RenderTarget[0].DestBlend = D3D11_BLEND_SRC_COLOR;
    check(dev->CreateBlendState(&b, &multiply));
    b.RenderTarget[0].BlendEnable = FALSE;
    check(dev->CreateBlendState(&b, &opaque));
    D3D11_RASTERIZER_DESC r{};
    r.FillMode = D3D11_FILL_SOLID;
    r.CullMode = D3D11_CULL_NONE;
    r.ScissorEnable = TRUE;
    check(dev->CreateRasterizerState(&r, &raster));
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
    check(dev->CreateBuffer(&desc, &init, &result));
    return result;
  }

  void render(const Frame& f, unsigned w, unsigned h) override {
    ctx->ClearState();
    resize(w, h);
    ComPtr<ID3D11Texture2D> back;
    check(chain->GetBuffer(0, IID_PPV_ARGS(&back)));
    ComPtr<ID3D11RenderTargetView> target;
    check(dev->CreateRenderTargetView(back.Get(), nullptr, &target));
    ctx->OMSetRenderTargets(1, target.GetAddressOf(), nullptr);
    ctx->ClearRenderTargetView(target.Get(), &f.clear.r);
    if (f.batches.empty()) {
      return;
    }
    auto vb = buffer(D3D11_BIND_VERTEX_BUFFER, f.vertices.size() * sizeof(Vertex2D), f.vertices.data());
    auto ib = buffer(D3D11_BIND_INDEX_BUFFER, f.indices.size(), f.indices.data());
    auto tex = buffer(D3D11_BIND_SHADER_RESOURCE, f.pixels.size() * 4, f.pixels.data());
    D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format = DXGI_FORMAT_R32_TYPELESS;
    srv.ViewDimension = D3D11_SRV_DIMENSION_BUFFEREX;
    srv.BufferEx = {0, UINT(f.pixels.size()), D3D11_BUFFEREX_SRV_FLAG_RAW};
    ComPtr<ID3D11ShaderResourceView> view;
    check(dev->CreateShaderResourceView(tex.Get(), &srv, &view));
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
    ctx->PSSetConstantBuffers(0, 1, cb.GetAddressOf());
    const std::array blendStates{opaque.Get(), blend.Get(), additive.Get(), subtractive.Get(), multiply.Get()};
    auto mode = BlendMode::AlphaBlend;
    for (auto& b : f.batches) {
      if (mode != b.blend) {
        mode = b.blend;
        ctx->OMSetBlendState(blendStates[static_cast<size_t>(mode)], nullptr, ~0u);
      }
      ctx->UpdateSubresource(cb.Get(), 0, nullptr, &f.textures.at(b.texture), 0, 0);
      RECT rect{b.x, b.y, b.x + b.w, b.y + b.h};
      ctx->RSSetScissorRects(1, &rect);
      ctx->DrawIndexed(b.count, b.first, 0);
    }
  }

  bool read(std::vector<uint8_t>& pixels) override {
    ComPtr<ID3D11Texture2D> back;
    check(chain->GetBuffer(0, IID_PPV_ARGS(&back)));
    D3D11_TEXTURE2D_DESC desc;
    back->GetDesc(&desc);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    desc.MiscFlags = 0;
    ComPtr<ID3D11Texture2D> copy;
    check(dev->CreateTexture2D(&desc, nullptr, &copy));
    ctx->CopyResource(copy.Get(), back.Get());
    D3D11_MAPPED_SUBRESOURCE mapped;
    check(ctx->Map(copy.Get(), 0, D3D11_MAP_READ, 0, &mapped));
    pixels.resize(width * height * 4);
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
