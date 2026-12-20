#include "DirectX.hpp"
#include <d3d12.h>

namespace glacier::render {
namespace {
struct DX12 final : DirectX {
  ComPtr<ID3D12Device> dev;
  ComPtr<ID3D12CommandQueue> queue;
  ComPtr<ID3D12GraphicsCommandList> list;
  ComPtr<ID3D12CommandAllocator> allocator;
  ComPtr<ID3D12RootSignature> root;
  ComPtr<ID3D12PipelineState> pipeline, additive, opaque, subtractive, multiply;
  ComPtr<ID3D12DescriptorHeap> heap;
  ComPtr<ID3D12Fence> fence;
  UINT64 serial = 0;

  DX12(Surface& s, bool sync)
  : DirectX(sync) {
    if (!check(D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&dev)), "D3D12CreateDevice")) {
      return;
    }

    D3D12_COMMAND_QUEUE_DESC desc{};
    if (!check(dev->CreateCommandQueue(&desc, IID_PPV_ARGS(&queue)), "CreateCommandQueue")) {
      return;
    }

    setup(s, queue.Get());
    if (!error.empty()) {
      return;
    }

    if (!check(dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)), "CreateFence")) {
      return;
    }

    if (!check(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator)), "CreateCommandAllocator")) {
      return;
    }

    if (!check(dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator.Get(), nullptr, IID_PPV_ARGS(&list)), "CreateCommandList")) {
      return;
    }

    if (!check(list->Close(), "Close")) {
      return;
    }

    D3D12_DESCRIPTOR_HEAP_DESC hd{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 1};
    if (!check(dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&heap)), "CreateDescriptorHeap")) {
      return;
    }

    D3D12_ROOT_PARAMETER params[2]{};
    params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
    params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    params[1].Constants = {0, 0, 4};
    D3D12_ROOT_SIGNATURE_DESC sig{2, params, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT};
    ComPtr<ID3DBlob> blob;
    if (!check(D3D12SerializeRootSignature(&sig, D3D_ROOT_SIGNATURE_VERSION_1, &blob, nullptr), "D3D12SerializeRootSignature")) {
      return;
    }

    if (!check(dev->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&root)), "CreateRootSignature")) {
      return;
    }

    auto v = compile(ShaderStageKind::Vertex, "vs_5_0");
    if (!v) {
      return;
    }

    auto p = compile(ShaderStageKind::Fragment, "ps_5_0");
    if (!p) {
      return;
    }

    D3D12_INPUT_ELEMENT_DESC attrs[] = {{"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0}, {"TEXCOORD", 1, DXGI_FORMAT_R32G32_FLOAT, 0, 8}, {"TEXCOORD", 2, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 16}};
    D3D12_GRAPHICS_PIPELINE_STATE_DESC state{};
    state.pRootSignature = root.Get();
    state.VS = {v->GetBufferPointer(), v->GetBufferSize()};
    state.PS = {p->GetBufferPointer(), p->GetBufferSize()};
    state.InputLayout = {attrs, 3};
    state.SampleMask = ~0u;
    state.BlendState.RenderTarget[0] = {
        TRUE, FALSE, D3D12_BLEND_SRC_ALPHA, D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_OP_ADD, D3D12_BLEND_ONE, D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_OP_ADD, D3D12_LOGIC_OP_NOOP, 15};
    state.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    state.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    state.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    state.NumRenderTargets = 1;
    state.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
    state.SampleDesc.Count = 1;
    if (!check(dev->CreateGraphicsPipelineState(&state, IID_PPV_ARGS(&pipeline)), "CreateGraphicsPipelineState")) {
      return;
    }

    auto& blend = state.BlendState.RenderTarget[0];
    blend.DestBlend = blend.DestBlendAlpha = D3D12_BLEND_ONE;
    if (!check(dev->CreateGraphicsPipelineState(&state, IID_PPV_ARGS(&additive)), "CreateGraphicsPipelineState")) {
      return;
    }

    blend.SrcBlendAlpha = D3D12_BLEND_ZERO;
    blend.BlendOp = D3D12_BLEND_OP_REV_SUBTRACT;
    if (!check(dev->CreateGraphicsPipelineState(&state, IID_PPV_ARGS(&subtractive)), "CreateGraphicsPipelineState")) {
      return;
    }

    blend.BlendOp = D3D12_BLEND_OP_ADD;
    blend.SrcBlend = D3D12_BLEND_ZERO;
    blend.DestBlend = D3D12_BLEND_SRC_COLOR;
    if (!check(dev->CreateGraphicsPipelineState(&state, IID_PPV_ARGS(&multiply)), "CreateGraphicsPipelineState")) {
      return;
    }

    blend.BlendEnable = FALSE;
    if (!check(dev->CreateGraphicsPipelineState(&state, IID_PPV_ARGS(&opaque)), "CreateGraphicsPipelineState")) {
      return;
    }
  }

  ComPtr<ID3D12Resource> buffer(UINT64 size, const void* data) {
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = size;
    desc.Height = desc.DepthOrArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ComPtr<ID3D12Resource> result;
    D3D12_HEAP_PROPERTIES props{data ? D3D12_HEAP_TYPE_UPLOAD : D3D12_HEAP_TYPE_READBACK};
    if (!check(dev->CreateCommittedResource(&props, D3D12_HEAP_FLAG_NONE, &desc, data ? D3D12_RESOURCE_STATE_GENERIC_READ : D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&result)),
               "CreateCommittedResource")) {
      return {};
    }

    if (data) {
      void* out;
      if (!check(result->Map(0, nullptr, &out), "Map")) {
        return {};
      }

      memcpy(out, data, size);
      result->Unmap(0, nullptr);
    }

    return result;
  }

  ComPtr<ID3D12Resource> start(D3D12_RESOURCE_STATES usage) {
    if (!check(allocator->Reset(), "Reset")) {
      return {};
    }

    if (!check(list->Reset(allocator.Get(), pipeline.Get()), "Reset")) {
      return {};
    }

    ComPtr<ID3D12Resource> back;
    if (!check(chain->GetBuffer(chain->GetCurrentBackBufferIndex(), IID_PPV_ARGS(&back)), "GetBuffer")) {
      return {};
    }

    transition(back.Get(), D3D12_RESOURCE_STATE_PRESENT, usage);
    return back;
  }

  void transition(ID3D12Resource* r, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to) {
    D3D12_RESOURCE_BARRIER b{};
    b.Transition = {r, 0, from, to};
    list->ResourceBarrier(1, &b);
  }

  void finish(ID3D12Resource* back, D3D12_RESOURCE_STATES usage) {
    transition(back, usage, D3D12_RESOURCE_STATE_PRESENT);
    if (!check(list->Close(), "Close")) {
      return;
    }

    ID3D12CommandList* lists[] = {list.Get()};
    queue->ExecuteCommandLists(1, lists);
    if (!check(queue->Signal(fence.Get(), ++serial), "Signal")) {
      return;
    }

    if (!check(fence->SetEventOnCompletion(serial, nullptr), "SetEventOnCompletion")) {
      return;
    }
  }

  void render(const Frame& f, unsigned w, unsigned h) override {
    resize(w, h);
    if (!error.empty()) {
      return;
    }

    auto back = start(D3D12_RESOURCE_STATE_RENDER_TARGET);
    if (!back) {
      return;
    }

    auto handle = heap->GetCPUDescriptorHandleForHeapStart();
    dev->CreateRenderTargetView(back.Get(), nullptr, handle);
    list->OMSetRenderTargets(1, &handle, FALSE, nullptr);
    list->ClearRenderTargetView(handle, &f.clear.r, 0, nullptr);
    ComPtr<ID3D12Resource> vb;
    ComPtr<ID3D12Resource> ib;
    ComPtr<ID3D12Resource> tex;
    if (!f.batches.empty()) {
      UINT bytes = UINT(f.vertices.size() * sizeof(Vertex2D));
      vb = buffer(bytes, f.vertices.data());
      if (!vb) {
        return;
      }

      ib = buffer(f.indices.size(), f.indices.data());
      if (!ib) {
        return;
      }

      tex = buffer(f.pixels.size() * 4, f.pixels.data());
      if (!tex) {
        return;
      }

      list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
      D3D12_VERTEX_BUFFER_VIEW vertices{vb->GetGPUVirtualAddress(), bytes, sizeof(Vertex2D)};
      list->IASetVertexBuffers(0, 1, &vertices);
      D3D12_INDEX_BUFFER_VIEW indices{ib->GetGPUVirtualAddress(), UINT(f.indices.size()), DXGI_FORMAT_R32_UINT};
      list->IASetIndexBuffer(&indices);
      D3D12_VIEWPORT vp{0, 0, float(w), float(h), 0, 1};
      list->RSSetViewports(1, &vp);
      list->SetGraphicsRootSignature(root.Get());
      list->SetGraphicsRootShaderResourceView(0, tex->GetGPUVirtualAddress());
      const std::array blendStates{opaque.Get(), pipeline.Get(), additive.Get(), subtractive.Get(), multiply.Get()};
      auto mode = BlendMode::AlphaBlend;
      for (auto& b : f.batches) {
        if (mode != b.blend) {
          mode = b.blend;
          list->SetPipelineState(blendStates[static_cast<size_t>(mode)]);
        }

        list->SetGraphicsRoot32BitConstants(1, 4, &b.texture, 0);
        RECT rect{b.x, b.y, b.x + b.w, b.y + b.h};
        list->RSSetScissorRects(1, &rect);
        list->DrawIndexedInstanced(b.count, 1, b.first, 0, 0);
      }
    }

    finish(back.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET);
  }

  bool read(std::vector<uint8_t>& pixels) override {
    if (!width || !height) {
      return false;
    }

    auto back = start(D3D12_RESOURCE_STATE_COPY_SOURCE);
    if (!back) {
      return false;
    }

    auto desc = back->GetDesc();
    UINT64 size;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp;
    dev->GetCopyableFootprints(&desc, 0, 1, 0, &fp, nullptr, nullptr, &size);
    auto copy = buffer(size, nullptr);
    if (!copy) {
      return false;
    }

    D3D12_TEXTURE_COPY_LOCATION dest{copy.Get(), D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT};
    dest.PlacedFootprint = fp;
    D3D12_TEXTURE_COPY_LOCATION src{back.Get(), D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX};
    list->CopyTextureRegion(&dest, 0, 0, 0, &src, nullptr);
    finish(back.Get(), D3D12_RESOURCE_STATE_COPY_SOURCE);
    if (!error.empty()) {
      return false;
    }

    void* data;
    if (!check(copy->Map(0, nullptr, &data), "Map")) {
      return false;
    }

    pixels.resize(size_t(width) * height * 4);
    for (UINT y = 0; y < height; y++) {
      memcpy(pixels.data() + width * y * 4, static_cast<uint8_t*>(data) + fp.Footprint.RowPitch * y, width * 4);
    }

    copy->Unmap(0, nullptr);
    return true;
  }
};
} // namespace

std::unique_ptr<Graphics> createDX12(Surface& s, bool sync) {
  return std::make_unique<DX12>(s, sync);
}
} // namespace glacier::render
