#include "K2GPU.h"
#include <dxcapi.h>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <stdexcept>
#include <cmath>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>
#pragma comment(lib,"windowsapp.lib")
#pragma comment(lib,"gdi32.lib")
#pragma comment(lib,"user32.lib")
#undef min
#undef max

namespace fs = std::filesystem;
using Microsoft::WRL::ComPtr;
namespace {
constexpr UINT eventBytes = 128 * 80;
static_assert(sizeof(K2Constants)==192 && sizeof(K2Prim)==48 && sizeof(K2Node)==32 && sizeof(K2Mat)==48);

void Check(HRESULT hr, const char* text) {
    if (FAILED(hr)) {
        char msg[512];
        sprintf_s(msg,"Kerr2: %s failed (0x%08X)",text,unsigned(hr));
        throw std::runtime_error(msg);
    }
}

fs::path Repo() {
    if (fs::exists(L"Kerr2/K2Render.hlsl")) return fs::current_path();
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr,exe,MAX_PATH);
    return fs::path(exe).parent_path() / L"../../..";
}

ComPtr<IDxcBlob> Compile(const wchar_t* shader) {
    ComPtr<IDxcCompiler> compiler;
    ComPtr<IDxcLibrary> lib;
    ComPtr<IDxcIncludeHandler> inc;
    Check(DxcCreateInstance(CLSID_DxcCompiler,IID_PPV_ARGS(&compiler)),"DXC compiler");
    Check(DxcCreateInstance(CLSID_DxcLibrary,IID_PPV_ARGS(&lib)),"DXC library");
    Check(lib->CreateIncludeHandler(&inc),"shader includes");
    auto dir = Repo()/L"Kerr2";
    auto file = dir/shader;
    ComPtr<IDxcBlobEncoding> src;
    UINT cp = CP_UTF8;
    Check(lib->CreateBlobFromFile(file.c_str(),&cp,&src),"read shader");
    LPCWSTR args[] = {L"-I",dir.c_str(),L"-O3"};
    ComPtr<IDxcOperationResult> res;
    Check(compiler->Compile(src.Get(),file.c_str(),L"main",L"cs_6_0",args,_countof(args),
                            nullptr,0,inc.Get(),&res),"compile");
    HRESULT status;
    Check(res->GetStatus(&status),"compiler status");
    if (FAILED(status)) {
        ComPtr<IDxcBlobEncoding> log;
        if (SUCCEEDED(res->GetErrorBuffer(&log)) && log)
            throw std::runtime_error(std::string((const char*)log->GetBufferPointer(),log->GetBufferSize()));
        Check(status,"shader");
    }
    ComPtr<IDxcBlob> code;
    Check(res->GetResult(&code),"shader blob");
    return code;
}
}

void K2GPU::Init(ID3D12Device* d, ID3D12CommandQueue* q) {
    D3D12_FEATURE_DATA_D3D12_OPTIONS options{};
    Check(d->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS,&options,sizeof options),"D3D12 options");
    if(!options.DoublePrecisionFloatShaderOps) throw std::runtime_error("Kerr2 requires shader doubles");
    device=d;
    queue=q;
    Check(q->GetTimestampFrequency(&freq),"timestamp frequency");
    Check(d->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence)),"fence");
    Check(d->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&alloc)),"allocator");
    Check(d->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,alloc.Get(),nullptr,IID_PPV_ARGS(&list)),"list");
    Check(list->Close(),"initial close");
    D3D12_QUERY_HEAP_DESC query{D3D12_QUERY_HEAP_TYPE_TIMESTAMP,2,0};
    Check(d->CreateQueryHeap(&query,IID_PPV_ARGS(&times)),"query heap");

    CD3DX12_ROOT_PARAMETER params[8];
    params[0].InitAsConstants(48,0);
    for (UINT i=0;i<3;i++) params[1+i].InitAsShaderResourceView(i);
    for (UINT i=0;i<4;i++) params[4+i].InitAsUnorderedAccessView(i);
    CD3DX12_ROOT_SIGNATURE_DESC desc(_countof(params),params);
    ComPtr<ID3DBlob> blob, err;
    Check(D3D12SerializeRootSignature(&desc,D3D_ROOT_SIGNATURE_VERSION_1,&blob,&err),"serialize signature");
    Check(d->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(&root)),"signature");
    auto pipeline = [&](const wchar_t* file,Ptr<ID3D12PipelineState>& pso) {
        auto cs = Compile(file);
        D3D12_COMPUTE_PIPELINE_STATE_DESC p{};
        p.pRootSignature=root.Get();
        p.CS={cs->GetBufferPointer(),cs->GetBufferSize()};
        Check(d->CreateComputePipelineState(&p,IID_PPV_ARGS(&pso)),"compute PSO");
    };
    pipeline(L"K2Render.hlsl",render);
    pipeline(L"K2Scale.hlsl",scale);
}

K2GPU::Buffer K2GPU::Allocate(UINT64 size, D3D12_HEAP_TYPE type, D3D12_RESOURCE_STATES state) {
    Buffer b;
    CD3DX12_HEAP_PROPERTIES heap(type);
    auto desc=CD3DX12_RESOURCE_DESC::Buffer(size,
        state==D3D12_RESOURCE_STATE_UNORDERED_ACCESS ? D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS : D3D12_RESOURCE_FLAG_NONE);
    // Default buffers automatically promote from COMMON at first GPU use and decay after Execute.
    auto initial = type==D3D12_HEAP_TYPE_DEFAULT ? D3D12_RESOURCE_STATE_COMMON : state;
    Check(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,initial,nullptr,IID_PPV_ARGS(&b)),"buffer");
    return b;
}

void K2GPU::Begin() {
    Check(alloc->Reset(),"allocator reset");
    Check(list->Reset(alloc.Get(),nullptr),"list reset");
}

void K2GPU::Submit() {
    Check(list->Close(),"close");
    ID3D12CommandList* cmds[]={list.Get()};
    queue->ExecuteCommandLists(1,cmds);
    Check(queue->Signal(fence.Get(),++seq),"signal");
    if (fence->GetCompletedValue()<seq)
        Check(fence->SetEventOnCompletion(seq,nullptr),"fence wait");
    Check(device->GetDeviceRemovedReason(),"device");
}

void K2GPU::Upload(const std::vector<K2Prim>& p,const std::vector<K2Node>& n,const std::vector<K2Mat>& m) {
    Buffer staging[3];
    Begin();
    auto upload = [&](UINT slot,const auto& data) {
        const size_t size=std::max(size_t(1),data.size())*sizeof(data[0]);
        staging[slot]=Allocate(size,D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ);
        void* dst;
        D3D12_RANGE empty{};
        Check(staging[slot]->Map(0,&empty,&dst),"upload map");
        if (data.empty()) memset(dst,0,size);
        else memcpy(dst,data.data(),size);
        staging[slot]->Unmap(0,nullptr);
        scene[slot]=Allocate(size,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_COPY_DEST);
        list->CopyResource(scene[slot].Get(),staging[slot].Get());
        auto barrier=CD3DX12_RESOURCE_BARRIER::Transition(scene[slot].Get(),D3D12_RESOURCE_STATE_COPY_DEST,
                                                         D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        list->ResourceBarrier(1,&barrier);
    };
    upload(0,p);
    upload(1,n);
    upload(2,m);
    Submit();
}

// Opaque native-resolution help strip. It never enters HDR, captures or the
// physical pixel buffer. Since Submit waits for its fence, one upload suffices.
void K2GPU::Help(const std::wstring& text){
    showHelp=!text.empty();
    if(!showHelp || text==lastHelp) return;
    constexpr UINT bytes=1024*48*4;
    if(!help) help=Allocate(bytes,D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ);
    BITMAPINFO info={};
    auto& h=info.bmiHeader;
    h.biSize=sizeof h; h.biWidth=1024; h.biHeight=-48; h.biPlanes=1; h.biBitCount=32;
    void* bits=nullptr;
    auto dc=CreateCompatibleDC(nullptr);
    auto bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
    if(!dc || !bitmap){
        if(dc) DeleteDC(dc);
        if(bitmap) DeleteObject(bitmap);
        showHelp=false;
        return;
    }
    auto old=SelectObject(dc,bitmap);
    auto font=CreateFontW(-16,0,0,0,FW_MEDIUM,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Segoe UI");
    auto priorFont=SelectObject(dc,font);
    RECT r={0,0,1024,48};
    SetBkColor(dc,RGB(24,22,18));
    ExtTextOutW(dc,0,0,ETO_OPAQUE,&r,nullptr,0,nullptr);
    SetTextColor(dc,RGB(245,245,245));
    r.left=12; r.top=3;
    DrawTextW(dc,text.c_str(),-1,&r,DT_LEFT|DT_NOPREFIX);
    GdiFlush();
    void* dst=nullptr;
    D3D12_RANGE empty={};
    auto hr=help->Map(0,&empty,&dst);
    if(SUCCEEDED(hr)){
        memcpy(dst,bits,bytes);
        help->Unmap(0,nullptr);
        lastHelp=text;
    }
    SelectObject(dc,priorFont); SelectObject(dc,old);
    DeleteObject(font); DeleteObject(bitmap); DeleteDC(dc);
    Check(hr,"help upload");
}

double K2GPU::Render(const K2Constants& c,ID3D12Resource* target,std::vector<unsigned>* rgba,std::vector<float>* inspect) {
    const UINT w=c.cWidth,h=c.cHeight;
    const UINT64 count=UINT64(w)*h;
    const UINT tw=target ? UINT(target->GetDesc().Width) : 0;
    const UINT th=target ? target->GetDesc().Height : 0;
    const UINT stride=(tw+63)&~63u;
    const bool resize=target && (tw!=w || th!=h || stride!=w);
    if (!scene[0] || !count) throw std::runtime_error("Kerr2: missing scene or invalid dimensions");
    auto ensure = [&](Buffer& b,UINT64 bytes) {
        if (!b || b->GetDesc().Width<bytes)
            b=Allocate(bytes,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    };
    ensure(hdr,16*count);
    ensure(pixels,4*count);
    ensure(events,eventBytes);
    ensure(scaled,resize ? UINT64(stride)*th*4 : 4);
    const UINT64 offset=16+eventBytes;
    const UINT64 bytes=offset+(rgba ? 4*count : 0);
    if (!readback || readback->GetDesc().Width<bytes)
        readback=Allocate(bytes,D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST);
    Begin();
    auto transition = [&](ID3D12Resource* b,D3D12_RESOURCE_STATES from,D3D12_RESOURCE_STATES to) {
        auto bar=CD3DX12_RESOURCE_BARRIER::Transition(b,from,to);
        list->ResourceBarrier(1,&bar);
    };
    auto uavBarrier = [&]() {
        auto bar=CD3DX12_RESOURCE_BARRIER::UAV(nullptr);
        list->ResourceBarrier(1,&bar);
    };
    constexpr auto uav=D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
    constexpr auto src=D3D12_RESOURCE_STATE_COPY_SOURCE;
    list->SetComputeRootSignature(root.Get());
    list->SetPipelineState(render.Get());
    list->SetComputeRoot32BitConstants(0,48,&c,0);
    for (UINT i=0;i<3;i++) list->SetComputeRootShaderResourceView(1+i,scene[i]->GetGPUVirtualAddress());
    list->SetComputeRootUnorderedAccessView(4,hdr->GetGPUVirtualAddress());
    list->SetComputeRootUnorderedAccessView(5,pixels->GetGPUVirtualAddress());
    list->SetComputeRootUnorderedAccessView(6,events->GetGPUVirtualAddress());
    list->SetComputeRootUnorderedAccessView(7,scaled->GetGPUVirtualAddress());
    list->EndQuery(times.Get(),D3D12_QUERY_TYPE_TIMESTAMP,0);
    list->Dispatch((w+7)/8,(h+7)/8,1);
    uavBarrier();
    if (resize) {
        UINT dims[]={w,h,tw,th,stride};
        list->SetPipelineState(scale.Get());
        list->SetComputeRoot32BitConstants(0,5,dims,0);
        list->Dispatch((tw+7)/8,(th+7)/8,1);
        uavBarrier();
    }
    list->EndQuery(times.Get(),D3D12_QUERY_TYPE_TIMESTAMP,1);
    list->ResolveQueryData(times.Get(),D3D12_QUERY_TYPE_TIMESTAMP,0,2,readback.Get(),0);
    if (target) {
        auto b=(resize ? scaled : pixels).Get();
        transition(b,uav,src);
        transition(target,D3D12_RESOURCE_STATE_PRESENT,D3D12_RESOURCE_STATE_COPY_DEST);
        D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{0,{DXGI_FORMAT_R8G8B8A8_UNORM,tw,th,1,stride*4}};
        CD3DX12_TEXTURE_COPY_LOCATION to(target,0u),from(b,fp);
        list->CopyTextureRegion(&to,0,0,0,&from,nullptr);
        if(showHelp){
            D3D12_PLACED_SUBRESOURCE_FOOTPRINT strip{0,{DXGI_FORMAT_R8G8B8A8_UNORM,1024,48,1,4096}};
            CD3DX12_TEXTURE_COPY_LOCATION source(help.Get(),strip);
            D3D12_BOX box{0,0,0,std::min(tw,1024u),std::min(th,48u),1};
            list->CopyTextureRegion(&to,0,0,0,&source,&box);
        }
        transition(target,D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_PRESENT);
        transition(b,src,uav);
    }
    auto copy = [&](Buffer& b,UINT64 at,UINT64 size) {
        transition(b.Get(),uav,src);
        list->CopyBufferRegion(readback.Get(),at,b.Get(),0,size);
        transition(b.Get(),src,uav);
    };
    if (inspect) copy(events,16,eventBytes);
    if (rgba) copy(pixels,offset,4*count);
    Submit();
    if (rgba) rgba->resize(count);
    if (inspect) inspect->resize(eventBytes/sizeof(float));
    D3D12_RANGE read{0,bytes},empty{};
    void* data;
    Check(readback->Map(0,&read,&data),"readback map");
    UINT64 stamps[2];
    memcpy(stamps,data,16);
    if (inspect) memcpy(inspect->data(),(char*)data+16,eventBytes);
    if (rgba) memcpy(rgba->data(),(char*)data+offset,4*count);
    readback->Unmap(0,&empty);
    return 1000.*double(stamps[1]-stamps[0])/double(freq);
}

namespace {
struct GPUEvent {
    K2Vec x; float dt;
    K2Vec pin; float n;
    K2Vec pout; float R;
    float g; UINT obj,action,kind;
    UINT steps,rejects,candidates,unsafe;
};
static_assert(sizeof(GPUEvent)==80);
using namespace winrt::Windows::Data::Json;
K2Vec Vec(JsonArray const& a) {
    return {float(a.GetNumberAt(0)),float(a.GetNumberAt(1)),float(a.GetNumberAt(2))};
}
std::ostream& operator<<(std::ostream& out,const K2Vec& v) {
    return out<<'['<<v.x<<','<<v.y<<','<<v.z<<']';
}
struct Apartment {
    HRESULT hr=RoInitialize(RO_INIT_MULTITHREADED);
    ~Apartment(){ if (SUCCEEDED(hr)) RoUninitialize(); }
};
}

// Adapter for the frozen input format. Never reads expected output.
// The host only packs geometry, local directions and requested branches.
void K2GPU::Capture(const std::wstring& directory) {
    Apartment apartment;
    if (apartment.hr!=RPC_E_CHANGED_MODE) Check(apartment.hr,"RoInitialize");
    fs::path dir(directory);
    fs::create_directories(dir);
    for (auto file : {"paths.json","flat.u8","ring.u8"})
        if (fs::exists(dir/file)) throw std::runtime_error("Kerr2: capture requires fresh destination");
    std::ifstream in(Repo()/L"Kerr-Phase2/Kerr-Phase2/Referenz/faelle.json");
    if (!in) throw std::runtime_error("Kerr2: missing faelle.json");
    std::string source((std::istreambuf_iterator<char>(in)),{});
    JsonArray cases=JsonArray::Parse(winrt::to_hstring(source));
    std::ofstream out(dir/"paths.json");
    out.exceptions(std::ios::badbit|std::ios::failbit);
    out<<std::setprecision(9)<<"[\n";
    std::vector<K2Prim> prim;
    std::vector<K2Mat> mats;
    auto prepare=[&](K2Constants& c) {
        std::vector<K2Node> nodes;
        if (!prim.empty()) K2Build(prim,nodes);
        c.cNodeCount=UINT(nodes.size());
        c.cPrimCount=UINT(prim.size());
        c.cMaxSteps=4096;
        c.cRplus=1.f+sqrtf(1.f-c.cA*c.cA);
        c.cRtol=2e-7f;
        c.cAtol=1e-7f;
        Upload(prim,nodes,mats);
    };
    for (UINT i=0;i<cases.Size();++i) {
        JsonObject test=cases.GetObjectAt(i);
        K2Constants c{};
        c.cMode=2;
        c.cWidth=c.cHeight=1;
        c.cM=float(test.GetNamedNumber(L"M"));
        c.cA=float(test.GetNamedNumber(L"a"));
        c.cEye=Vec(test.GetNamedArray(L"x0"));
        c.cFwd=Vec(test.GetNamedArray(L"d0"));
        c.cSkyRadius=float(test.GetNamedNumber(L"sky"));
        c.cMaxBounce=UINT(test.GetNamedNumber(L"max_events",32));
        c.cFocal=1;
        auto branches=test.GetNamedString(L"branches",L"");
        for (UINT k=0;k<branches.size() && k<32;++k)
            if (branches[k]==L'R') c.cTestRay|=1u<<k;
        auto objects=test.GetNamedArray(L"objects");
        prim.clear();
        mats.clear();
        for (UINT j=0;j<objects.Size();++j) {
            JsonObject obj=objects.GetObjectAt(j);
            K2Mat m{};
            auto kind=obj.GetNamedString(L"kind");
            m.type=kind==L"stop" ? 4 : kind==L"mirror" ? 5 : 2;
            m.ior=float(obj.GetNamedNumber(L"ior",1));
            if (obj.GetNamedString(L"id")==test.GetNamedString(L"inside",L"")) c.cFocal=m.ior;
            mats.push_back(m);
            if (obj.HasKey(L"plane_z")) {
                float z=float(obj.GetNamedNumber(L"plane_z")),r=float(obj.GetNamedNumber(L"extent"));
                prim.push_back({{-r,-r,z},1,{r,-r,z},j,{r,r,z},j});
                prim.push_back({{-r,-r,z},1,{r,r,z},j,{-r,r,z},j});
            } else {
                prim.push_back({Vec(obj.GetNamedArray(L"C")),0,{float(obj.GetNamedNumber(L"radius")),0,0},j,{},j});
            }
        }
        prepare(c);
        std::vector<float> raw;
        Render(c,nullptr,nullptr,&raw);
        if (i) out<<",\n";
        out<<R"({"name":)"<<winrt::to_string(test.GetNamedValue(L"name").Stringify())<<R"(,"events":[)";
        for (UINT k=0;k<128;k++) {
            GPUEvent e;
            memcpy(&e,raw.data()+20*k,sizeof(e));
            if (!e.kind) break;
            if (k) out<<',';
            out<<R"({"id":)";
            if (e.kind==1) out<<winrt::to_string(objects.GetObjectAt(e.obj).GetNamedValue(L"id").Stringify());
            else out<<(e.kind==2 ? "\"bh\"" : e.kind==3 ? "\"sky\"" : "\"open\"");
            out<<R"(,"action":")"<<char(e.action)<<R"(","x":)"<<e.x<<R"(,"pin":)"<<e.pin
               <<R"(,"pout":)"<<e.pout<<R"(,"dt":)"<<e.dt<<R"(,"n":)"<<e.n<<R"(,"R":)"<<e.R<<R"(,"g":)";
            if (e.kind==2) out<<"null"; else out<<e.g;
            out<<"}";
        }
        out<<"]}";
    }
    out<<"\n]\n";
    out.close();

    for (int gravity=0;gravity<=1;++gravity) {
        K2Constants c{};
        c.cMode=1;
        c.cM=float(gravity);
        c.cEye={20,0,0};
        c.cFwd={-1,0,0};
        c.cRight={0,1,0};
        c.cUp={0,0,1};
        c.cWidth=960;
        c.cHeight=540;
        c.cFocal=float(270*sqrt(3.0));
        c.cSkyRadius=32;
        c.cMaxBounce=1;
        prim={{{-10,0,0},0,{1,0,0},0,{},0}};
        mats={K2Mat{}};
        mats[0].type=4;
        prepare(c);
        std::vector<unsigned> classes;
        Render(c,nullptr,&classes);
        std::ofstream mask(dir/(gravity ? "ring.u8" : "flat.u8"),std::ios::binary);
        mask.exceptions(std::ios::badbit|std::ios::failbit);
        for (unsigned v:classes) mask.put(char(v>255 ? 255 : v));
        mask.close();
    }
}

