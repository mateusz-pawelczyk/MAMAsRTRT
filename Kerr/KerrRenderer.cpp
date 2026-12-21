// KerrRenderer.cpp - see KerrRenderer.h and Kerr/README_Kerr.md.
#include "KerrRenderer.h"
#include <dxcapi.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <fstream>
#undef min
#undef max

using Microsoft::WRL::ComPtr;

namespace {

void Check(HRESULT hr, const char* what)
{
    if (FAILED(hr)) {
        char buf[256];
        sprintf_s(buf, "Kerr: %s failed (hr=0x%08X)", what, static_cast<unsigned>(hr));
        throw std::runtime_error(buf);
    }
}

constexpr double kPi = 3.14159265358979323846;

double IscoPrograde(double a)
{
    double z1 = 1 + std::cbrt(1 - a * a) * (std::cbrt(1 + a) + std::cbrt(1 - a));
    double z2 = std::sqrt(3 * a * a + z1 * z1);
    return 3 + z2 - std::sqrt((3 - z1) * (3 + z1 + 2 * z2));
}

// Kerr shaders live in <repo>\Kerr. Search the working directory first, then relative to the exe
// (bin\x64\<Config>\ -> repo), so the program also works when started from another folder.
std::wstring FindShaderDir()
{
    wchar_t full[MAX_PATH];
    if (GetFileAttributesW(L"Kerr\\KerrMath.hlsli") != INVALID_FILE_ATTRIBUTES) {
        GetFullPathNameW(L"Kerr\\", MAX_PATH, full, nullptr);
        return full;
    }
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring dir(exe);
    dir = dir.substr(0, dir.find_last_of(L"\\/") + 1);
    std::wstring cand = dir + L"..\\..\\..\\Kerr\\";
    GetFullPathNameW(cand.c_str(), MAX_PATH, full, nullptr);
    if (GetFileAttributesW((std::wstring(full) + L"KerrMath.hlsli").c_str()) != INVALID_FILE_ATTRIBUTES)
        return full;
    throw std::runtime_error("Kerr: shader folder 'Kerr' not found (start from the repository folder)");
}

ComPtr<IDxcBlob> CompileCS(const std::wstring& dir, const wchar_t* file)
{
    static ComPtr<IDxcCompiler> compiler;
    static ComPtr<IDxcLibrary> library;
    static ComPtr<IDxcIncludeHandler> includes;
    if (!compiler) {
        Check(DxcCreateInstance(CLSID_DxcCompiler, IID_PPV_ARGS(&compiler)), "DxcCreateInstance(compiler)");
        Check(DxcCreateInstance(CLSID_DxcLibrary, IID_PPV_ARGS(&library)), "DxcCreateInstance(library)");
        Check(library->CreateIncludeHandler(&includes), "CreateIncludeHandler");
    }
    std::wstring path = dir + file;
    UINT32 cp = CP_UTF8;
    ComPtr<IDxcBlobEncoding> src;
    Check(library->CreateBlobFromFile(path.c_str(), &cp, &src), "read Kerr shader");
    LPCWSTR args[] = { L"-I", dir.c_str(), L"-O3" };
    ComPtr<IDxcOperationResult> res;
    Check(compiler->Compile(src.Get(), path.c_str(), L"main", L"cs_6_0", args, _countof(args), nullptr, 0,
                            includes.Get(), &res), "Compile");
    HRESULT status;
    res->GetStatus(&status);
    if (FAILED(status)) {
        ComPtr<IDxcBlobEncoding> errors;
        res->GetErrorBuffer(&errors);
        std::string msg = "Kerr shader compile error:\n";
        if (errors && errors->GetBufferSize())
            msg.append(static_cast<const char*>(errors->GetBufferPointer()), errors->GetBufferSize());
        OutputDebugStringA(msg.c_str());
        throw std::runtime_error(msg);
    }
    ComPtr<IDxcBlob> blob;
    res->GetResult(&blob);
    return blob;
}

D3D12_RESOURCE_BARRIER Transition(ID3D12Resource* r, D3D12_RESOURCE_STATES a, D3D12_RESOURCE_STATES b)
{
    return CD3DX12_RESOURCE_BARRIER::Transition(r, a, b);
}

double Percentile(std::vector<double> v, double p)
{
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    double idx = p * (v.size() - 1);
    size_t i = static_cast<size_t>(idx);
    double f = idx - i;
    return (i + 1 < v.size()) ? v[i] * (1 - f) + v[i + 1] * f : v[i];
}

} // namespace

// Root constants of KerrGeodesic.hlsl (28 DWORDs). Doubles travel as (lo, hi) uint pairs.
struct KerrRenderer::GeoConstants
{
    double a, sinI, cosI, kL, kE0, kE1, kTh, focal;
    float width, height, R, rIn;
    float rOut, rPlus, rMinus, disk;
    float jx, jy; UINT layer; UINT pad;
};
static_assert(sizeof(double) == 8, "double");

struct ShadeConstants
{
    UINT width, height, mode, layers;
    float phase, omega8, rIn, exposure;
    UINT flags;
    float fmax, spotAmp, spotWidth;
};

void KerrRenderer::Init(ID3D12Device5* device, ID3D12CommandQueue* queue, UINT width, UINT height)
{
    m_device = device;
    m_queue = queue;
    m_width = width;
    m_height = height;

    D3D12_FEATURE_DATA_D3D12_OPTIONS opts = {};
    Check(m_device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS, &opts, sizeof(opts)), "CheckFeatureSupport");
    if (!opts.DoublePrecisionFloatShaderOps)
        throw std::runtime_error("Kerr: GPU has no double-precision shader support (needed for the root classification)");

    CompileShaders();
    ResetPhase();
    // the large buffers (8 RGBA32F layers, ~265 MB at 1080p) are created on first use only
}

bool KerrRenderer::EnsureResources(std::string* err)
{
    try {
        CreateResources();
        return true;
    } catch (const std::exception& e) {
        if (err) *err = e.what();
        return false;
    }
}

void KerrRenderer::CompileShaders()
{
    std::wstring dir = FindShaderDir();
    ComPtr<IDxcBlob> geo = CompileCS(dir, L"KerrGeodesic.hlsl");
    ComPtr<IDxcBlob> shade = CompileCS(dir, L"KerrShade.hlsl");

    CD3DX12_DESCRIPTOR_RANGE range;
    range.Init(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 2, 0);
    CD3DX12_ROOT_PARAMETER params[2];
    params[0].InitAsConstants(32, 0);
    params[1].InitAsDescriptorTable(1, &range);
    CD3DX12_ROOT_SIGNATURE_DESC desc(2, params);
    ComPtr<ID3DBlob> blob, err;
    Check(D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &err), "SerializeRootSignature");
    Check(m_device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&m_rootSig)),
          "CreateRootSignature");

    D3D12_COMPUTE_PIPELINE_STATE_DESC pso = {};
    pso.pRootSignature = m_rootSig.Get();
    pso.CS = { geo->GetBufferPointer(), geo->GetBufferSize() };
    Check(m_device->CreateComputePipelineState(&pso, IID_PPV_ARGS(&m_geoPso)), "CreateComputePipelineState(geo)");
    pso.CS = { shade->GetBufferPointer(), shade->GetBufferSize() };
    Check(m_device->CreateComputePipelineState(&pso, IID_PPV_ARGS(&m_shadePso)), "CreateComputePipelineState(shade)");
}

void KerrRenderer::CreateResources()
{
    if (m_queryReadback) return;   // last resource created below: everything is in place
    m_geo.Reset(); m_out.Reset(); m_heap.Reset(); m_queryHeap.Reset();   // retry after a failed attempt
    CD3DX12_HEAP_PROPERTIES def(D3D12_HEAP_TYPE_DEFAULT);
    auto geoDesc = CD3DX12_RESOURCE_DESC::Tex2D(DXGI_FORMAT_R32G32B32A32_FLOAT, m_width, m_height, kMaxLayers, 1, 1, 0,
                                                D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
    Check(m_device->CreateCommittedResource(&def, D3D12_HEAP_FLAG_NONE, &geoDesc, D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
                                            nullptr, IID_PPV_ARGS(&m_geo)), "create geodesic buffer");
    m_geo->SetName(L"Kerr geodesic layers");
    auto outDesc = CD3DX12_RESOURCE_DESC::Tex2D(DXGI_FORMAT_R8G8B8A8_UNORM, m_width, m_height, 1, 1, 1, 0,
                                                D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
    Check(m_device->CreateCommittedResource(&def, D3D12_HEAP_FLAG_NONE, &outDesc, D3D12_RESOURCE_STATE_COPY_SOURCE,
                                            nullptr, IID_PPV_ARGS(&m_out)), "create Kerr output");
    m_out->SetName(L"Kerr output");

    D3D12_DESCRIPTOR_HEAP_DESC hd = {};
    hd.NumDescriptors = 4;   // [0] geo layers, [1] output, [2] capture target, [3] output again
    hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    Check(m_device->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&m_heap)), "CreateDescriptorHeap");
    m_descSize = m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

    D3D12_UNORDERED_ACCESS_VIEW_DESC uav = {};
    uav.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
    uav.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2DARRAY;
    uav.Texture2DArray.ArraySize = kMaxLayers;
    CD3DX12_CPU_DESCRIPTOR_HANDLE h(m_heap->GetCPUDescriptorHandleForHeapStart());
    m_device->CreateUnorderedAccessView(m_geo.Get(), nullptr, &uav, h);
    D3D12_UNORDERED_ACCESS_VIEW_DESC uo = {};
    uo.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    uo.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
    m_device->CreateUnorderedAccessView(m_out.Get(), nullptr, &uo, h.Offset(1, m_descSize));
    m_device->CreateUnorderedAccessView(m_out.Get(), nullptr, &uo, h.Offset(2, m_descSize));

    D3D12_QUERY_HEAP_DESC qd = {};
    qd.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
    qd.Count = 4;
    Check(m_device->CreateQueryHeap(&qd, IID_PPV_ARGS(&m_queryHeap)), "CreateQueryHeap");
    CD3DX12_HEAP_PROPERTIES rb(D3D12_HEAP_TYPE_READBACK);
    auto qb = CD3DX12_RESOURCE_DESC::Buffer(4 * sizeof(UINT64));
    Check(m_device->CreateCommittedResource(&rb, D3D12_HEAP_FLAG_NONE, &qb, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                            IID_PPV_ARGS(&m_queryReadback)), "timestamp readback");
    UINT64 freq = 0;
    Check(m_queue->GetTimestampFrequency(&freq), "GetTimestampFrequency");
    m_tsPeriodMs = 1000.0 / static_cast<double>(freq);
}

void KerrRenderer::FillGeoConstants(GeoConstants& c, const Pose& p, bool disk, UINT w, UINT h, UINT layer,
                                    float jx, float jy) const
{
    const double a = p.a, R = p.R, th = p.inclDeg * kPi / 180.0;
    const double S = std::sin(th), C = std::cos(th);
    const double sig = R * R + a * a * C * C;
    const double del = R * R - 2 * R + a * a;
    const double A = (R * R + a * a) * (R * R + a * a) - a * a * del * S * S;
    c.a = a; c.sinI = S; c.cosI = C;
    c.kL = std::sqrt(A / sig);             // L = -sqrt(A/Sigma) sin(theta) n_phi        (ZAMO tetrad)
    c.kE0 = std::sqrt(sig * del / A);      // E = alpha + omega L, alpha = sqrt(Sigma Delta / A)
    c.kE1 = 2 * a * R / A;                 // omega = 2 a R / A (frame dragging of the ZAMO)
    c.kTh = std::sqrt(sig);                // p_theta = sqrt(Sigma) n_up
    c.focal = 0.5 * h / std::tan(0.5 * p.fovYDeg * kPi / 180.0);
    c.width = static_cast<float>(w); c.height = static_cast<float>(h);
    c.R = static_cast<float>(R);
    c.rIn = static_cast<float>(IscoPrograde(a));
    c.rOut = 12.0f;
    c.rPlus = static_cast<float>(1 + std::sqrt(1 - a * a));
    c.rMinus = static_cast<float>(1 - std::sqrt(1 - a * a));
    c.disk = disk ? 1.0f : 0.0f;
    c.jx = jx; c.jy = jy; c.layer = layer; c.pad = 0;
}

void KerrRenderer::ResetPhase()
{
    m_simTime = 0.0;
    m_phase = 3.8;   // reception phase of the reference PNG (PRUEFUNG.md)
}

void KerrRenderer::OnKeyDown(UINT8 key)
{
    bool repeat = m_keys[key];
    m_keys[key] = true;
    if (repeat) return;   // auto-repeat: toggles act once per press
    switch (key) {
    case '1': case '2': case '3': case '4': {
        View v = static_cast<View>(key - '1');
        bool diskBefore = m_view != ViewSkyGrid, diskAfter = v != ViewSkyGrid;
        m_view = v;
        if (diskBefore != diskAfter) Invalidate();
        break;
    }
    case VK_HOME: case 'R':
        m_pose = Pose();
        ResetPhase();
        Invalidate();
        break;
    case 'P': m_paused = !m_paused; break;
    case 'T': m_useEmissionTime = !m_useEmissionTime; break;
    case 'O': m_showOpen = !m_showOpen; break;
    case 'B': m_colorBar = !m_colorBar; break;
    case VK_OEM_PLUS: case VK_ADD: m_exposure *= 1.25f; break;
    case VK_OEM_MINUS: case VK_SUBTRACT: m_exposure /= 1.25f; break;
    case VK_OEM_COMMA: if (m_paused) m_phase -= 0.1; break;
    case VK_OEM_PERIOD: if (m_paused) m_phase += 0.1; break;
    default: break;
    }
}

void KerrRenderer::OnKeyUp(UINT8 key) { m_keys[key] = false; }
void KerrRenderer::ReleaseKeys() { std::fill(std::begin(m_keys), std::end(m_keys), false); }

void KerrRenderer::Update(double dt)
{
    dt = std::min(std::max(dt, 0.0), 0.1);
    if (m_bench.state != BenchState::Off && m_bench.state != BenchState::Done) {
        BenchStep();
    } else {
        double fine = m_keys[VK_SHIFT] ? 0.2 : 1.0;
        double da = ((m_keys[VK_RIGHT] ? 1 : 0) - (m_keys[VK_LEFT] ? 1 : 0)) * 0.2 * fine * dt;
        double di = ((m_keys[VK_UP] ? 1 : 0) - (m_keys[VK_DOWN] ? 1 : 0)) * 20.0 * fine * dt;
        if (da != 0.0 || di != 0.0) {
            const double na = std::min(std::max(m_pose.a + da, 0.0), 0.99);
            const double ni = std::min(std::max(m_pose.inclDeg + di, 3.0), 89.0);
            if (na != m_pose.a || ni != m_pose.inclDeg) {   // held at a limit: keep the cached layers
                m_pose.a = na;
                m_pose.inclDeg = ni;
                Invalidate();
            }
        }
    }
    // Reception phase of the spot relative to the ZAMO camera, advancing with
    // Omega(8) - omega_cam per unit of BL coordinate time (PRUEFUNG.md).
    if (!m_paused && m_bench.state != BenchState::Sweep) {
        const double a = m_pose.a, R = m_pose.R, th = m_pose.inclDeg * kPi / 180.0;
        const double del = R * R - 2 * R + a * a;
        const double A = (R * R + a * a) * (R * R + a * a) - a * a * del * std::sin(th) * std::sin(th);
        const double omegaCam = 2 * a * R / A;
        const double omega8 = 1.0 / (std::pow(8.0, 1.5) + a);
        double dts = dt * m_timeScale;
        m_simTime += dts;
        m_phase += (omega8 - omegaCam) * dts;
        m_phase = std::remainder(m_phase, 2 * kPi);
    }
}

void KerrRenderer::DispatchGeodesics(ID3D12GraphicsCommandList4* cl, UINT layer)
{
    // R2 low-discrepancy jitter; layer 0 is the pixel centre
    float jx = 0.0f, jy = 0.0f;
    if (layer > 0) {
        double fx = 0.5 + layer * 0.7548776662466927, fy = 0.5 + layer * 0.5698402909980532;
        jx = static_cast<float>(fx - std::floor(fx) - 0.5);
        jy = static_cast<float>(fy - std::floor(fy) - 0.5);
    }
    GeoConstants c;
    FillGeoConstants(c, m_pose, m_view != ViewSkyGrid, m_width, m_height, layer, jx, jy);
    cl->SetComputeRoot32BitConstants(0, sizeof(c) / 4, &c, 0);
    cl->Dispatch((m_width + 7) / 8, (m_height + 7) / 8, 1);
}

void KerrRenderer::Record(ID3D12GraphicsCommandList4* cl, ID3D12Resource* backBuffer)
{
    ID3D12DescriptorHeap* heaps[] = { m_heap.Get() };
    cl->SetDescriptorHeaps(1, heaps);
    cl->SetComputeRootSignature(m_rootSig.Get());
    cl->SetComputeRootDescriptorTable(1, m_heap->GetGPUDescriptorHandleForHeapStart());

    // 1. geodesics: after a change only the centre layer (fast response); while idle two more
    //    jittered layers per frame until kMaxLayers are available.
    m_layersThisFrame = 0;
    cl->EndQuery(m_queryHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 0);
    if (m_dirty || m_validLayers < kMaxLayers) {
        cl->SetPipelineState(m_geoPso.Get());
        UINT first = m_dirty ? 0 : m_validLayers;
        UINT count = m_dirty ? 1 : std::min<UINT>(2, kMaxLayers - m_validLayers);
        if (m_bench.state == BenchState::Sweep) count = 1;
        for (UINT l = first; l < first + count; ++l) DispatchGeodesics(cl, l);
        m_validLayers = first + count;
        m_layersThisFrame = count;
        m_dirty = false;
        D3D12_RESOURCE_BARRIER uavb = CD3DX12_RESOURCE_BARRIER::UAV(m_geo.Get());
        cl->ResourceBarrier(1, &uavb);
    }
    cl->EndQuery(m_queryHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 1);

    // 2. shading
    D3D12_RESOURCE_BARRIER b0 = Transition(m_out.Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    cl->ResourceBarrier(1, &b0);
    DispatchShade(cl);
    cl->EndQuery(m_queryHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 2);
    cl->ResolveQueryData(m_queryHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 0, 3, m_queryReadback.Get(), 0);

    // 3. copy into the back buffer
    D3D12_RESOURCE_BARRIER b1[2] = {
        Transition(m_out.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE),
        Transition(backBuffer, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_DEST) };
    cl->ResourceBarrier(2, b1);
    cl->CopyResource(backBuffer, m_out.Get());
    D3D12_RESOURCE_BARRIER b2 = Transition(backBuffer, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_RENDER_TARGET);
    cl->ResourceBarrier(1, &b2);
}

void KerrRenderer::DispatchShade(ID3D12GraphicsCommandList4* cl)
{
    cl->SetPipelineState(m_shadePso.Get());
    const double a = m_pose.a;
    const double rIn = IscoPrograde(a);
    const double rPeak = 49.0 / 36.0 * rIn;   // maximum of (1 - sqrt(rIn/r)) / r^3
    ShadeConstants s = {};
    s.width = m_width; s.height = m_height; s.mode = m_view; s.layers = m_validLayers;
    s.phase = static_cast<float>(m_phase);
    s.omega8 = static_cast<float>(1.0 / (std::pow(8.0, 1.5) + a));
    s.rIn = static_cast<float>(rIn);
    s.exposure = m_exposure;
    s.flags = (m_useEmissionTime ? 1u : 0u) | (m_showOpen ? 2u : 0u) | (m_colorBar ? 4u : 0u);
    s.fmax = static_cast<float>((1 - std::sqrt(rIn / rPeak)) / (rPeak * rPeak * rPeak));
    s.spotAmp = 1.0f;
    s.spotWidth = 0.7f;
    cl->SetComputeRoot32BitConstants(0, sizeof(s) / 4, &s, 0);
    cl->Dispatch((m_width + 7) / 8, (m_height + 7) / 8, 1);
}

// ------------------------------------------------------------------ snapshot (image check)
// Renders one view with all supersampling layers synchronously and writes a 24-bit BMP.
bool KerrRenderer::Snapshot(const std::wstring& file, const Shot& shot, std::string* err)
{
    const Pose savedPose = m_pose; const View savedView = m_view; const double savedPhase = m_phase;
    const bool savedEm = m_useEmissionTime;
    m_pose = shot.pose; m_view = shot.view; m_phase = shot.phase; m_useEmissionTime = shot.emissionTime;
    bool ok = true;
    try {
        CreateResources();
        D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp = {};
        UINT64 total = 0;
        D3D12_RESOURCE_DESC od = m_out->GetDesc();
        m_device->GetCopyableFootprints(&od, 0, 1, 0, &fp, nullptr, nullptr, &total);
        CD3DX12_HEAP_PROPERTIES rb(D3D12_HEAP_TYPE_READBACK);
        auto bd = CD3DX12_RESOURCE_DESC::Buffer(total);
        ComPtr<ID3D12Resource> readback;
        Check(m_device->CreateCommittedResource(&rb, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                IID_PPV_ARGS(&readback)), "snapshot readback");
        ComPtr<ID3D12CommandAllocator> alloc;
        ComPtr<ID3D12GraphicsCommandList4> cl;
        Check(m_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&alloc)), "snapshot allocator");
        Check(m_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc.Get(), nullptr, IID_PPV_ARGS(&cl)),
              "snapshot list");
        ID3D12DescriptorHeap* heaps[] = { m_heap.Get() };
        cl->SetDescriptorHeaps(1, heaps);
        cl->SetComputeRootSignature(m_rootSig.Get());
        cl->SetComputeRootDescriptorTable(1, m_heap->GetGPUDescriptorHandleForHeapStart());
        cl->SetPipelineState(m_geoPso.Get());
        for (UINT l = 0; l < kMaxLayers; ++l) DispatchGeodesics(cl.Get(), l);
        m_validLayers = kMaxLayers;
        D3D12_RESOURCE_BARRIER uavb = CD3DX12_RESOURCE_BARRIER::UAV(m_geo.Get());
        cl->ResourceBarrier(1, &uavb);
        D3D12_RESOURCE_BARRIER b0 = Transition(m_out.Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        cl->ResourceBarrier(1, &b0);
        DispatchShade(cl.Get());
        D3D12_RESOURCE_BARRIER b1 = Transition(m_out.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE);
        cl->ResourceBarrier(1, &b1);
        CD3DX12_TEXTURE_COPY_LOCATION dst(readback.Get(), fp), src(m_out.Get(), 0);
        cl->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
        Check(cl->Close(), "snapshot close");
        ID3D12CommandList* lists[] = { cl.Get() };
        m_queue->ExecuteCommandLists(1, lists);
        ComPtr<ID3D12Fence> fence;
        Check(m_device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)), "snapshot fence");
        Check(m_queue->Signal(fence.Get(), 1), "snapshot signal");
        HANDLE ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        Check(fence->SetEventOnCompletion(1, ev), "snapshot wait");
        WaitForSingleObject(ev, INFINITE);
        CloseHandle(ev);

        const BYTE* data = nullptr;
        D3D12_RANGE rr = { 0, static_cast<SIZE_T>(total) };
        Check(readback->Map(0, &rr, reinterpret_cast<void**>(const_cast<BYTE**>(&data))), "snapshot map");
        const UINT w = m_width, h = m_height, rowBytes = (w * 3 + 3) & ~3u;
        std::vector<BYTE> bmp(54 + static_cast<size_t>(rowBytes) * h, 0);
        auto put32 = [&](size_t o, UINT v) { memcpy(&bmp[o], &v, 4); };
        bmp[0] = 'B'; bmp[1] = 'M'; put32(2, static_cast<UINT>(bmp.size())); put32(10, 54); put32(14, 40);
        put32(18, w); put32(22, h); bmp[26] = 1; bmp[28] = 24; put32(34, rowBytes * h);
        for (UINT y = 0; y < h; ++y) {
            const BYTE* src = data + fp.Offset + static_cast<UINT64>(y) * fp.Footprint.RowPitch;
            BYTE* dstRow = &bmp[54 + static_cast<size_t>(h - 1 - y) * rowBytes];   // BMP rows bottom-up
            for (UINT x = 0; x < w; ++x) { dstRow[3 * x] = src[4 * x + 2]; dstRow[3 * x + 1] = src[4 * x + 1]; dstRow[3 * x + 2] = src[4 * x]; }
        }
        D3D12_RANGE none = { 0, 0 };
        readback->Unmap(0, &none);
        std::ofstream out(file, std::ios::binary);
        out.write(reinterpret_cast<const char*>(bmp.data()), static_cast<std::streamsize>(bmp.size()));
        if (!out) throw std::runtime_error("cannot write snapshot");
    } catch (const std::exception& e) {
        if (err) *err = e.what();
        ok = false;
    }
    m_pose = savedPose; m_view = savedView; m_phase = savedPhase; m_useEmissionTime = savedEm;
    Invalidate();
    return ok;
}

void KerrRenderer::AfterFrame(double cpuFrameMs)
{
    UINT64* ts = nullptr;
    D3D12_RANGE rr = { 0, 3 * sizeof(UINT64) };
    if (SUCCEEDED(m_queryReadback->Map(0, &rr, reinterpret_cast<void**>(&ts)))) {
        m_lastGeoMs = (ts[1] - ts[0]) * m_tsPeriodMs;
        m_lastShadeMs = (ts[2] - ts[1]) * m_tsPeriodMs;
        D3D12_RANGE none = { 0, 0 };
        m_queryReadback->Unmap(0, &none);
    }
    m_lastGeoLayers = m_layersThisFrame;
    m_lastCpuMs = cpuFrameMs;
    if (m_bench.state != BenchState::Off && m_bench.state != BenchState::Done) BenchRecord();
}

std::wstring KerrRenderer::Title(double fps) const
{
    static const wchar_t* names[] = { L"Scheibe+Fleck", L"Himmelsgitter", L"Frequenzverhaeltnis g", L"Laufzeit dt" };
    wchar_t t[400];
    swprintf_s(t, L"MAMAsRTRT Kerr | a=%.3f i=%.1f\u00b0 | %s | Phase %.2f rad%s%s | Lagen %u/%u | Geo %.2f ms (%u) Shade %.2f ms | %.0f FPS",
               m_pose.a, m_pose.inclDeg, names[m_view], m_phase, m_paused ? L" (Pause)" : L"",
               m_useEmissionTime ? L" t_em" : L" eingefroren", m_validLayers, kMaxLayers,
               m_lastGeoMs, m_lastGeoLayers, m_lastShadeMs, fps);
    return t;
}

std::string KerrRenderer::StatsLine() const
{
    char t[300];
    sprintf_s(t, "kerr a=%.4f incl=%.3f view=%d phase=%.4f emission_time=%d layers=%u geo_ms=%.3f(%u) shade_ms=%.3f",
              m_pose.a, m_pose.inclDeg, static_cast<int>(m_view), m_phase, m_useEmissionTime ? 1 : 0, m_validLayers,
              m_lastGeoMs, m_lastGeoLayers, m_lastShadeMs);
    return t;
}

// ------------------------------------------------------------------ capture
bool KerrRenderer::Capture(const std::wstring& file, const Pose& pose, bool disk, UINT w, UINT h, std::string* err)
{
    try {
        CreateResources();
        CD3DX12_HEAP_PROPERTIES def(D3D12_HEAP_TYPE_DEFAULT);
        auto td = CD3DX12_RESOURCE_DESC::Tex2D(DXGI_FORMAT_R32G32B32A32_FLOAT, w, h, 1, 1, 1, 0,
                                               D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
        ComPtr<ID3D12Resource> tex;
        Check(m_device->CreateCommittedResource(&def, D3D12_HEAP_FLAG_NONE, &td, D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
                                                nullptr, IID_PPV_ARGS(&tex)), "capture texture");
        D3D12_UNORDERED_ACCESS_VIEW_DESC uav = {};
        uav.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
        uav.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2DARRAY;
        uav.Texture2DArray.ArraySize = 1;
        CD3DX12_CPU_DESCRIPTOR_HANDLE hc(m_heap->GetCPUDescriptorHandleForHeapStart(), 2, m_descSize);
        m_device->CreateUnorderedAccessView(tex.Get(), nullptr, &uav, hc);

        D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp = {};
        UINT64 total = 0;
        m_device->GetCopyableFootprints(&td, 0, 1, 0, &fp, nullptr, nullptr, &total);
        CD3DX12_HEAP_PROPERTIES rb(D3D12_HEAP_TYPE_READBACK);
        auto bd = CD3DX12_RESOURCE_DESC::Buffer(total);
        ComPtr<ID3D12Resource> readback;
        Check(m_device->CreateCommittedResource(&rb, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                IID_PPV_ARGS(&readback)), "capture readback");

        ComPtr<ID3D12CommandAllocator> alloc;
        ComPtr<ID3D12GraphicsCommandList4> cl;
        Check(m_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&alloc)), "capture allocator");
        Check(m_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc.Get(), nullptr, IID_PPV_ARGS(&cl)),
              "capture list");
        ID3D12DescriptorHeap* heaps[] = { m_heap.Get() };
        cl->SetDescriptorHeaps(1, heaps);
        cl->SetComputeRootSignature(m_rootSig.Get());
        cl->SetComputeRootDescriptorTable(1, CD3DX12_GPU_DESCRIPTOR_HANDLE(m_heap->GetGPUDescriptorHandleForHeapStart(), 2, m_descSize));
        cl->SetPipelineState(m_geoPso.Get());
        GeoConstants c;
        FillGeoConstants(c, pose, disk, w, h, 0, 0.0f, 0.0f);   // exactly one ray through each pixel centre
        cl->SetComputeRoot32BitConstants(0, sizeof(c) / 4, &c, 0);
        cl->Dispatch((w + 7) / 8, (h + 7) / 8, 1);
        D3D12_RESOURCE_BARRIER b = Transition(tex.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE);
        cl->ResourceBarrier(1, &b);
        CD3DX12_TEXTURE_COPY_LOCATION dst(readback.Get(), fp), src(tex.Get(), 0);
        cl->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
        Check(cl->Close(), "capture close");
        ID3D12CommandList* lists[] = { cl.Get() };
        m_queue->ExecuteCommandLists(1, lists);

        ComPtr<ID3D12Fence> fence;
        Check(m_device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)), "capture fence");
        Check(m_queue->Signal(fence.Get(), 1), "capture signal");
        HANDLE ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        Check(fence->SetEventOnCompletion(1, ev), "capture wait");
        WaitForSingleObject(ev, INFINITE);
        CloseHandle(ev);

        // strip the row padding (RowPitch is 256-byte aligned) and write top row first
        const BYTE* data = nullptr;
        D3D12_RANGE rr = { 0, static_cast<SIZE_T>(total) };
        Check(readback->Map(0, &rr, reinterpret_cast<void**>(const_cast<BYTE**>(&data))), "capture map");
        std::ofstream out(file, std::ios::binary);
        if (!out) { readback->Unmap(0, nullptr); throw std::runtime_error("cannot open capture file"); }
        for (UINT y = 0; y < h; ++y)
            out.write(reinterpret_cast<const char*>(data + fp.Offset + static_cast<UINT64>(y) * fp.Footprint.RowPitch),
                      static_cast<std::streamsize>(w) * 16);
        D3D12_RANGE none = { 0, 0 };
        readback->Unmap(0, &none);
        out.close();
        if (!out) throw std::runtime_error("write failed");
        return true;
    } catch (const std::exception& e) {
        if (err) *err = e.what();
        return false;
    }
}

// ------------------------------------------------------------------ cache check
long long KerrRenderer::VerifyCacheAgainstRecompute(std::string* report)
{
    try {
        CreateResources();
        // 1. read back the cached layer 0 (must not be dirty: it is what the last frames displayed)
        if (m_dirty || m_validLayers == 0) { if (report) *report = "cache empty"; return -1; }
        D3D12_RESOURCE_DESC gd = m_geo->GetDesc();
        D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp = {};
        UINT64 total = 0;
        m_device->GetCopyableFootprints(&gd, 0, 1, 0, &fp, nullptr, nullptr, &total);
        CD3DX12_HEAP_PROPERTIES rb(D3D12_HEAP_TYPE_READBACK);
        auto bd = CD3DX12_RESOURCE_DESC::Buffer(total);
        ComPtr<ID3D12Resource> readback;
        Check(m_device->CreateCommittedResource(&rb, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                IID_PPV_ARGS(&readback)), "cache readback");
        ComPtr<ID3D12CommandAllocator> alloc;
        ComPtr<ID3D12GraphicsCommandList4> cl;
        Check(m_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&alloc)), "cache allocator");
        Check(m_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc.Get(), nullptr, IID_PPV_ARGS(&cl)), "cache list");
        D3D12_RESOURCE_BARRIER b0 = Transition(m_geo.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE);
        cl->ResourceBarrier(1, &b0);
        CD3DX12_TEXTURE_COPY_LOCATION dst(readback.Get(), fp), src(m_geo.Get(), 0);   // subresource 0 = layer 0
        cl->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
        D3D12_RESOURCE_BARRIER b1 = Transition(m_geo.Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        cl->ResourceBarrier(1, &b1);
        Check(cl->Close(), "cache close");
        ID3D12CommandList* lists[] = { cl.Get() };
        m_queue->ExecuteCommandLists(1, lists);
        ComPtr<ID3D12Fence> fence;
        Check(m_device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)), "cache fence");
        Check(m_queue->Signal(fence.Get(), 1), "cache signal");
        HANDLE ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        Check(fence->SetEventOnCompletion(1, ev), "cache wait");
        WaitForSingleObject(ev, INFINITE);
        CloseHandle(ev);
        std::vector<float> cached(static_cast<size_t>(m_width) * m_height * 4);
        const BYTE* data = nullptr;
        D3D12_RANGE rr = { 0, static_cast<SIZE_T>(total) };
        Check(readback->Map(0, &rr, reinterpret_cast<void**>(const_cast<BYTE**>(&data))), "cache map");
        for (UINT y = 0; y < m_height; ++y)
            memcpy(&cached[static_cast<size_t>(y) * m_width * 4], data + fp.Offset + static_cast<UINT64>(y) * fp.Footprint.RowPitch, m_width * 16);
        D3D12_RANGE none = { 0, 0 };
        readback->Unmap(0, &none);

        // 2. forced recomputation through the capture path (own texture, own command list)
        wchar_t tmp[MAX_PATH], tmpFile[MAX_PATH];
        GetTempPathW(MAX_PATH, tmp);
        GetTempFileNameW(tmp, L"krr", 0, tmpFile);
        std::string err;
        if (!Capture(tmpFile, m_pose, m_view != ViewSkyGrid, m_width, m_height, &err)) { if (report) *report = err; return -1; }
        std::vector<float> fresh(cached.size());
        {
            std::ifstream in(tmpFile, std::ios::binary);
            in.read(reinterpret_cast<char*>(fresh.data()), static_cast<std::streamsize>(fresh.size() * 4));
        }
        DeleteFileW(tmpFile);
        long long bad = 0;
        for (size_t i = 0; i < cached.size(); i += 4)
            if (memcmp(&cached[i], &fresh[i], 16) != 0) ++bad;
        if (report) {
            char t[200];
            sprintf_s(t, "cache layer 0 vs forced recompute (a=%.4f incl=%.3f disk=%d, %ux%u): %lld mismatching pixels",
                      m_pose.a, m_pose.inclDeg, m_view != ViewSkyGrid ? 1 : 0, m_width, m_height, bad);
            *report = t;
        }
        return bad;
    } catch (const std::exception& e) {
        if (report) *report = e.what();
        return -1;
    }
}

// ------------------------------------------------------------------ benchmark
// Warm-up, then (1) a reproducible inclination sweep with full recomputation every frame
// (one geodesic layer per frame), then (2) a fixed camera with the animated spot, where only the
// shading pass runs on 8 cached layers.
static const int kBenchWarm = 240, kBenchSweep = 600, kBenchAnim = 600;

void KerrRenderer::StartBench(const std::wstring& dir)
{
    m_bench = Bench();
    m_bench.dir = dir;
    m_bench.state = BenchState::WarmUp;
    m_pose = Pose();
    m_view = ViewMain;
    ResetPhase();
    Invalidate();
}

void KerrRenderer::BenchStep()
{
    Bench& b = m_bench;
    if (b.state == BenchState::WarmUp || b.state == BenchState::Sweep) {
        // inclination 74 -> 30 -> 74 deg, triangle wave, 0.25 deg per frame
        int f = b.frame % 352;
        m_pose.inclDeg = 74.0 - 0.25 * (f < 176 ? f : 352 - f);
        Invalidate();
    } else if (b.state == BenchState::Animate) {
        if (m_pose.inclDeg != 74.0) { m_pose.inclDeg = 74.0; Invalidate(); }
    }
}

void KerrRenderer::BenchRecord()
{
    Bench& b = m_bench;
    ++b.frame;
    if (b.state == BenchState::WarmUp) {
        if (b.frame >= kBenchWarm) { b.state = BenchState::Sweep; b.frame = 0; }
    } else if (b.state == BenchState::Sweep) {
        b.sweepGeo.push_back(m_lastGeoMs);
        b.sweepShade.push_back(m_lastShadeMs);
        b.sweepCpu.push_back(m_lastCpuMs);
        if (b.frame >= kBenchSweep) { b.state = BenchState::Animate; b.frame = 0; m_pose.inclDeg = 74.0; Invalidate(); }
    } else if (b.state == BenchState::Animate) {
        if (m_lastGeoLayers > 0) {                 // still filling the cache: per-layer cost
            b.layerGeo.push_back(m_lastGeoMs / m_lastGeoLayers);
            b.frame = 0;
            return;
        }
        b.animShade.push_back(m_lastShadeMs);
        b.animCpu.push_back(m_lastCpuMs);
        if (b.frame >= kBenchAnim) {
            b.state = BenchState::Done;
            std::wstring path = b.dir + L"\\kerr-bench.txt";
            FILE* f = nullptr;
            if (_wfopen_s(&f, path.c_str(), L"w") != 0 || !f) { b.exitCode = 2; return; }
            fprintf(f, "Kerr benchmark, internal resolution %ux%u, GPU timestamps (ms) per pass, CPU = frame interval\n",
                    m_width, m_height);
            fprintf(f, "warm-up %d frames; sweep: inclination 74->30->74 deg, 0.25 deg/frame, full recompute (1 layer/frame)\n",
                    kBenchWarm);
            auto row = [&](const char* name, const std::vector<double>& v) {
                fprintf(f, "%-34s n=%4zu median %8.3f  p95 %8.3f  min %8.3f  max %8.3f\n", name, v.size(),
                        Percentile(v, 0.5), Percentile(v, 0.95), Percentile(v, 0.0), Percentile(v, 1.0));
            };
            std::vector<double> sweepTot(b.sweepGeo.size());
            for (size_t i = 0; i < sweepTot.size(); ++i) sweepTot[i] = b.sweepGeo[i] + b.sweepShade[i];
            row("sweep: geodesic pass (GPU)", b.sweepGeo);
            row("sweep: shade pass (GPU, 1 layer)", b.sweepShade);
            row("sweep: geodesic+shade (GPU)", sweepTot);
            row("sweep: frame interval (CPU)", b.sweepCpu);
            row("cache fill: geodesic per layer", b.layerGeo);
            row("animated spot: shade, 8 layers", b.animShade);
            row("animated spot: frame interval", b.animCpu);
            fclose(f);
            std::wstring csv = b.dir + L"\\kerr-bench.csv";
            if (_wfopen_s(&f, csv.c_str(), L"w") == 0 && f) {
                fprintf(f, "phase,index,geo_ms,shade_ms,cpu_ms\n");
                for (size_t i = 0; i < b.sweepGeo.size(); ++i)
                    fprintf(f, "sweep,%zu,%.4f,%.4f,%.4f\n", i, b.sweepGeo[i], b.sweepShade[i], b.sweepCpu[i]);
                for (size_t i = 0; i < b.animShade.size(); ++i)
                    fprintf(f, "animate,%zu,0,%.4f,%.4f\n", i, b.animShade[i], b.animCpu[i]);
                fclose(f);
            }
        }
    }
}
