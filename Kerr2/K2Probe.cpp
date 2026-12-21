// Standalone probe for the production pipeline. Not linked into the game.
#include "K2GPU.h"
#include <iostream>
using Microsoft::WRL::ComPtr;
int wmain(int argc,wchar_t** argv) {
    if (argc!=2) return 2;
    try {
#ifdef _DEBUG
        ComPtr<ID3D12Debug1> debug;
        if (FAILED(D3D12GetDebugInterface(IID_PPV_ARGS(&debug)))) return 5;
        debug->EnableDebugLayer();
        bool validation=GetEnvironmentVariableW(L"MAMAS_GPU_VALIDATION",nullptr,0)>0;
        debug->SetEnableGPUBasedValidation(validation);
        std::cout<<"D3D12 debug layer, GPU validation="<<validation<<std::endl;
#endif
        ComPtr<ID3D12Device> d;
        ComPtr<ID3D12CommandQueue> q;
        if (FAILED(D3D12CreateDevice(nullptr,D3D_FEATURE_LEVEL_12_0,IID_PPV_ARGS(&d)))) return 3;
        D3D12_COMMAND_QUEUE_DESC desc{};
        if (FAILED(d->CreateCommandQueue(&desc,IID_PPV_ARGS(&q)))) return 4;
        {
            K2GPU g;
            g.Init(d.Get(),q.Get());
            g.Capture(argv[1]);
#ifdef _DEBUG
            // Exercise the display path separately, including padded pitch.
            ComPtr<ID3D12Resource> target;
            CD3DX12_HEAP_PROPERTIES heap(D3D12_HEAP_TYPE_DEFAULT);
            auto tex=CD3DX12_RESOURCE_DESC::Tex2D(DXGI_FORMAT_R8G8B8A8_UNORM,63,37,1,1);
            if (FAILED(d->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&tex,D3D12_RESOURCE_STATE_PRESENT,
                                                 nullptr,IID_PPV_ARGS(&target)))) return 6;
            g.Upload({},{},{});
            K2Constants c{};
            c.cWidth=16; c.cHeight=9; c.cFocal=8; c.cFwd={-1,0,0};
            c.cEye={12,0,0}; c.cRight={0,1,0}; c.cUp={0,0,1};
            c.cRplus=2; c.cMaxSteps=256; c.cMaxBounce=4; c.cExposure=1;
            c.cSkyRadius=32; c.cRtol=2e-7f; c.cAtol=1e-7f; c.cAccumulate=1;
            for (c.cFrame=0;c.cFrame<3;c.cFrame++) g.Render(c,target.Get());
#endif
        }
#ifdef _DEBUG
        ComPtr<ID3D12InfoQueue> info;
        if (FAILED(d.As(&info))) return 7;
        UINT errors=0;
        for (UINT64 i=0;i<info->GetNumStoredMessages();i++) {
            SIZE_T size=0;
            info->GetMessage(i,nullptr,&size);
            std::vector<char> buf(size);
            auto msg=reinterpret_cast<D3D12_MESSAGE*>(buf.data());
            if (FAILED(info->GetMessage(i,msg,&size))) return 8;
            std::cout<<msg->pDescription<<std::endl;
            if (msg->Severity<=D3D12_MESSAGE_SEVERITY_WARNING) errors++;
        }
        std::cout<<"D3D12 warnings/errors="<<errors<<std::endl;
        if (errors) return 9;
#endif
    } catch (const std::exception& e) {
        std::cerr<<e.what()<<std::endl;
        return 1;
    }
}
