#pragma once
#include "../stdafx.h"
#include "K2Scene.h"
#include <vector>

// Single-flight compute backend. Owns its command list and fence. Render returns
// GPU milliseconds (including optional scale, excluding copies and Present).
class K2GPU {
public:
    void Init(ID3D12Device*, ID3D12CommandQueue*);
    void Upload(const std::vector<K2Prim>&, const std::vector<K2Node>&, const std::vector<K2Mat>&);
    double Render(const K2Constants&, ID3D12Resource* target=nullptr,
                  std::vector<unsigned>* rgba=nullptr, std::vector<float>* inspect=nullptr);
    void Help(const std::wstring&);
    void Capture(const std::wstring& dir);
private:
    template<class T> using Ptr = Microsoft::WRL::ComPtr<T>;
    using Buffer = Ptr<ID3D12Resource>;
    Buffer Allocate(UINT64 size, D3D12_HEAP_TYPE type, D3D12_RESOURCE_STATES state);
    void Begin();
    void Submit();
    Ptr<ID3D12Device> device;
    Ptr<ID3D12CommandQueue> queue;
    Ptr<ID3D12CommandAllocator> alloc;
    Ptr<ID3D12GraphicsCommandList> list;
    Ptr<ID3D12Fence> fence;
    Ptr<ID3D12QueryHeap> times;
    Ptr<ID3D12RootSignature> root;
    Ptr<ID3D12PipelineState> render, scale;
    UINT64 seq = 0, freq = 0;
    Buffer help;
    std::wstring lastHelp;
    bool showHelp=false;
    Buffer scene[3], hdr, pixels, events, scaled, readback;
};
