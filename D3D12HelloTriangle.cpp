//*********************************************************
//
// Copyright (c) Microsoft. All rights reserved.
// This code is licensed under the MIT License (MIT).
// THIS CODE IS PROVIDED *AS IS* WITHOUT WARRANTY OF
// ANY KIND, EITHER EXPRESS OR IMPLIED, INCLUDING ANY
// IMPLIED WARRANTIES OF FITNESS FOR A PARTICULAR
// PURPOSE, MERCHANTABILITY, OR NON-INFRINGEMENT.
//
//*********************************************************

/// TODO: creating BLAS for sphere



#include "stdafx.h"

#include "D3D12HelloTriangle.h"

#include "DXRHelper.h"
#include <fstream>
#include "nv_helpers_dx12/BottomLevelASGenerator.h"

#include "nv_helpers_dx12/RaytracingPipelineGenerator.h"
#include "nv_helpers_dx12/RootSignatureGenerator.h"

#include "Windowsx.h"
#include "glm/gtc/type_ptr.hpp"
#include "manipulator.h"

#include "BLASBuilder.h"

// Benchmark mode (environment variable MAMAS_BENCH=1): fixed random scene and a
// fixed camera looking over the sphere field, so frame times are comparable
// between runs. Normal starts are not affected.
static bool IsBenchMode() {
  char value[8] = {};
  return GetEnvironmentVariableA("MAMAS_BENCH", value, sizeof(value)) > 0 && value[0] == '1';
}
#include "OBJ_Loader.h"

D3D12HelloTriangle::D3D12HelloTriangle(UINT width, UINT height,
                                       std::wstring name)
    : DXSample(width, height, name), m_frameIndex(0),
      m_viewport(0.0f, 0.0f, static_cast<float>(width),
                 static_cast<float>(height)),
      m_scissorRect(0, 0, static_cast<LONG>(width), static_cast<LONG>(height)),
      m_rtvDescriptorSize(0) {}

UINT BaseObjectClass::totalInstanceCount = 0;
std::vector<std::pair<std::wstring, std::wstring>> BaseObjectClass::m_hitGroups;

void D3D12HelloTriangle::OnInit() {

  nv_helpers_dx12::CameraManip.setWindowSize(GetWidth(), GetHeight());
  nv_helpers_dx12::CameraManip.setLookat(
      glm::vec3(1.5f, 1.5f, 1.5f), glm::vec3(0, 0, 0), glm::vec3(0, 1, 0));
  startTime = std::chrono::high_resolution_clock::now();

  // Player starts on the ground at the corner of the field, looking over the
  // spheres (yaw 45 deg = towards +x/+z, slightly down).
  m_camera = new FPSCamera({ -1.5f, 0.0f, -1.5f }, 45.0f, -3.0f);
  
   m_screenWidth = GetSystemMetrics(SM_CXSCREEN);
   m_screenHeight = GetSystemMetrics(SM_CYSCREEN);


  m_frameBuffer.cameraMoved = false;
  LoadPipeline();
  LoadAssets();

  // Check the raytracing capabilities of the m_device
  CheckRaytracingSupport();

  // Setup the acceleration structures (AS) for raytracing. When setting up
  // geometry, each bottom-level AS has its own transform matrix.
  CreateAccelerationStructures();

  m_sphere->createInstanceBuffers();
  m_sphere->createMaterialBuffers();

  // Command lists are created in the recording state, but there is
  // nothing to record yet. The main loop expects it to be closed, so
  // close it now.
  ThrowIfFailed(m_commandList->Close());

  // Create the raytracing pipeline, associating the shader code to symbol names
  // and to their root signatures, and defining the amount of memory carried by
  // rays (ray payload)
  CreateRaytracingPipeline(); // #DXR

  // #DXR Extra: Per-Instance Data
  CreatePerInstanceConstantBuffers();

  // #DXR Extra: Per-Instance Data
  // Create a constant buffers, with a color for each vertex of the triangle,
  // for each triangle instance
  CreateGlobalConstantBuffer();

  // Allocate the buffer storing the raytracing output, with the same dimensions
  // as the target image
  CreateRaytracingOutputBuffer(); // #DXR
  CreateRaytracingAccumulatedOutputBuffer(); // #DXR

  // #DXR Extra - Refitting
  CreateInstancePropertiesBuffer();

  // #DXR Extra: Perspective Camera
  // Create a buffer to store the modelview and perspective camera matrices
  CreateCameraBuffer();

  CreateSceneConstantBuffer();
  CreateFrameIndexConstantBuffer();
  // Create the buffer containing the raytracing result (always output in a
  // UAV), and create the heap referencing the resources used by the raytracing,
  // such as the acceleration structure
  CreateShaderResourceHeap(); // #DXR

  // Create the shader binding table and indicating which shaders
  // are invoked for each instance in the  AS
  CreateShaderBindingTable();

  // The scene is static: upload instance/material data once (instead of every
  // frame) and move the data the GPU reads on every ray hit into video memory.
  m_sphere->updateInstanceBuffers();
  m_sphere->updateMaterialBuffers();
  UpdateInstancePropertiesBuffer();
  MoveStaticBuffersToDefaultHeap();

  // Collision world for the player (spheres and ground exist only now)
  SetupPlayerWorld();

  // Kerr black-hole mode (compute path, independent of the DXR scene)
  InitKerr();
}

//-----------------------------------------------------------------------------
// Kerr mode set-up and command line:
//   --kerr                         start in Kerr mode
//   --kerr-capture <dir>           write s0.bin, s94.bin, disk.bin (PRUEFUNG.md) and exit
//   --kerr-capture-pose <file> <a> <incl_deg> <disk 0|1> [w h]   one extra raw capture, then exit
//   --kerr-bench <dir>             timing run (kerr-bench.txt/.csv), then exit
//   --kerr-shots <dir>             render the views with all layers to BMP files, then exit
//   --kerr-selftest <dir>          scripted toggling/pose changes + cache check (exit 0 = pass)
// Exit codes of capture/bench runs: 0 ok, 2 error.
//
void D3D12HelloTriangle::EnterField() {
    if(!field.initialized){
        field.gpu.Init(m_device.Get(),m_commandQueue.Get());
        field.initialized=true;
    }
    if(!field.ready) {
        UINT count=m_sphere->getSphereInstanceCount();
        for(UINT i=0;i<=count;++i) {
            auto& m=BaseObjectClass::SceneMaterial(i);
            auto& group=BaseObjectClass::m_hitGroups.at(i).first;
            K2Mat mat={};
            XMStoreFloat3(&mat.albedo,m.attenuation);
            mat.type=group==L"SphereHitGroupDielectric"?2:group==L"SphereHitGroupMetal"?1:0;
            mat.ior=mat.type==2?m.refractionIndex:1;
            mat.rough=m.fuzz;
            field.mats.push_back(mat);
            if(i==count) break;
            auto t=m_instances[i].second;
            XMFLOAT3 center;
            XMStoreFloat3(&center,t.r[3]);
            float r=XMVectorGetX(XMVector3Length(t.r[0]));
            field.prims.push_back({center,0,{r,0,0},i,{},i});
        }
        XMFLOAT3 a={m_groundMin.x,0,m_groundMin.y}, b={a.x,0,m_groundMax.y};
        XMFLOAT3 c={m_groundMax.x,0,a.z}, d={c.x,0,b.z};
        field.prims.push_back({a,1,b,count,d,count});
        field.prims.push_back({a,1,d,count,c,count});
        field.mats.push_back({{},3,{0,0,1},1,0,0,{}});
        for(auto face:field.mesh){
            for(auto p:{&face.p0,&face.p1,&face.p2})
                XMStoreFloat3(p,XMVector3TransformCoord(XMLoadFloat3(p),m_instances.back().second));
            face.obj=face.mat=count+1;
            field.prims.push_back(face);
        }
        field.Setup();
        field.Pose(*m_camera,0);
    }
    SetKerrMode(false);
    field.active=true;
    field.frame=0;
    m_camera->AvoidHole({field.center.x,field.center.y,field.center.z},3.1f*field.scale);
    m_camera->Update(0);
}

void D3D12HelloTriangle::CheckField(const std::wstring& directory,bool bench){
    CreateDirectoryW(directory.c_str(),nullptr);
    std::ofstream out(directory+(bench?L"/times.csv":L"/inputs.txt"));
    if(!out) throw std::runtime_error("Can't open test log");
    auto key=[&](UINT8 k){OnKeyDown(k);OnKeyUp(k);};
    auto& cam=*m_camera;
    auto tick=[&](float dt){ if(cam.Update(dt)) field.frame=0; };
    if(!bench){
        field.divisor=8;
        auto sample=[&](const char* name){
            tick(.016f);
            auto c=field.Camera(cam,240,135);
            out<<name<<" "<<c.cEye.x<<" "<<c.cEye.y<<" "<<c.cEye.z<<" "<<c.cFocal<<" "<<c.cFrame<<" "<<field.fingerprint<<std::endl;
            if(c.cFrame || XMVectorGetX(XMVector3Length(XMLoadFloat3(&c.cEye)))<3)
                throw std::runtime_error("Unsafe pose or stale frame");
            std::vector<unsigned> a,b;
            field.gpu.Render(c,nullptr,&a);
            c.cAccumulate=0;
            field.gpu.Render(c,nullptr,&b);
            if(a!=b) throw std::runtime_error("Stale HDR");
            OnRender();
            return a;
        };
        auto initial=sample("initial");
        OnMouseMove(33,-17); if(sample("mouse")==initial) throw std::runtime_error("Mouse");
        OnKeyDown('W'); OnKeyDown(VK_SHIFT); sample("run");
        OnKeyDown(VK_SPACE); tick(.04f); sample("jump"); OnFocusLost();
        OnKeyDown('C'); OnMouseWheel(120); sample("zoom"); OnFocusLost();
        key('1'); OnKeyDown(VK_CONTROL); sample("crouch"); OnFocusLost();
        for(UINT8 k:{'2','3','G','0','G','9','V','V','V','V'}){ key(k); sample("key"); }
        key('K'); OnUpdate(); OnRender(); key('K'); sample("K");
        key('J'); OnUpdate(); OnRender(); key('J'); sample("J");
        key('1'); if(initial!=sample("reset")) throw std::runtime_error("Reset differs");
        cam.Preview(field.center.x,field.center.z,44,1,48);
        field.frame=0;
        sample("exclusion");
        out<<"PASS"<<std::endl;
        return;
    }
    using clock=std::chrono::steady_clock;
    out<<"run,width,height,sample,gpu_ms,total_ms,present_ms,frame,focal\n";
    D3D12_QUERY_HEAP_DESC query{D3D12_QUERY_HEAP_TYPE_TIMESTAMP,2,0};
    ThrowIfFailed(m_device->CreateQueryHeap(&query,IID_PPV_ARGS(&dxrTimes)));
    auto heap=CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_READBACK);
    UINT pitch=(4*GetWidth()+255)&~255u;
    auto buffer=CD3DX12_RESOURCE_DESC::Buffer(512+UINT64(pitch)*GetHeight());
    ThrowIfFailed(m_device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&buffer,
        D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&dxrReadback)));
    UINT64 frequency;
    ThrowIfFailed(m_commandQueue->GetTimestampFrequency(&frequency));
    for(int run=0;run<=7;++run){
        field.active=run!=0;
        field.gravity=run!=1;
        if(run==0){
            cam.AvoidHole({},0);
            cam.Preview(-1.5f,-1.5f,0,.9f-tanf(XMConvertToRadians(3.f))*sqrtf(4.5f),0);
            cam.OnKeyDown('R'); cam.OnKeyUp('R');
        } else {
            cam.AvoidHole({field.center.x,field.center.y,field.center.z},3.1f*field.scale);
            field.Pose(cam,run==3?1:run==4?2:0);
        }
        field.divisor=run==7?1:4;
        m_frameBuffer.frameIndex=0;
        m_frameBuffer.cameraMoved=true;
        const int warm=run==7?8:120, count=run==7?64:600;
        for(int i=-warm;i<count;++i){
            auto begin=clock::now();
            if(i==0) field.frame=0;
            if(run==2){
                field.Pose(cam,0,.4f*sinf(.025f*i));
                if(i%120>60) cam.OnKeyDown('C');
                tick(.016f);
            }
            if(run==6) field.frame=0;
            saveDxr=run==0 && (i+warm==63 || i+warm==719);
            if(run==0) OnUpdate();
            auto c=field.Camera(cam,GetWidth()/field.divisor,GetHeight()/field.divisor);
            OnRender();
            auto total=std::chrono::duration<double,std::milli>(clock::now()-begin).count();
            if(run==0){
                void* ptr;
                ThrowIfFailed(dxrReadback->Map(0,nullptr,&ptr));
                auto times=static_cast<UINT64*>(ptr);
                field.ms=1000.*double(times[1]-times[0])/frequency;
                if(saveDxr){
                    std::ofstream rgba(directory+(i+warm==63?L"/64.rgba":L"/720.rgba"),std::ios::binary);
                    for(UINT y=0;y<GetHeight();++y)
                        rgba.write(static_cast<char*>(ptr)+512+size_t(pitch)*y,4*GetWidth());
                }
                dxrReadback->Unmap(0,nullptr);
            }
            out<<run<<","<<(run?c.cWidth:GetWidth())<<","<<(run?c.cHeight:GetHeight())<<","<<i<<","<<field.ms<<","<<total<<","<<presentMs<<","<<c.cFrame<<","<<(run?c.cFocal:c.cFocal*field.divisor)<<"\n";
        }
        out.flush();
        if(run==0){dxrTimes.Reset();dxrReadback.Reset();}

    }
}

void D3D12HelloTriangle::InitKerr() {
  try {
    m_kerr.Init(m_device.Get(), m_commandQueue.Get(), GetWidth(), GetHeight());
    m_kerrAvailable = true;
  } catch (const std::exception& e) {
    m_kerrError = e.what();
    OutputDebugStringA((std::string("Kerr mode unavailable: ") + m_kerrError + "\n").c_str());
  }
  int argc = 0;
  LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  bool quit = false; int code = 0;
  for (int i = 1; i < argc; ++i) {
    std::wstring arg = argv[i];
    if (arg == L"--kerr2" || arg == L"--kerr2-shots" || arg == L"--kerr2-test" || arg == L"--kerr2-bench" || arg == L"--kerr2-capture") {
      quit=arg!=L"--kerr2";
      try {
        if(quit && i+1>=argc) throw std::runtime_error("Missing output directory");
        if(arg==L"--kerr2-capture"){
          field.gpu.Init(m_device.Get(),m_commandQueue.Get());
          field.gpu.Capture(argv[++i]);
        } else {
          EnterField();
          if(quit){
            std::wstring dir=argv[++i];
            if(arg==L"--kerr2-shots") field.Shots(*m_camera,dir,i+1<argc?_wtoi(argv[i+1]):0);
            else CheckField(dir,arg==L"--kerr2-bench");
          }
        }
      } catch(const std::exception& e) {
        std::ofstream("k2-error.txt")<<e.what(); code=2; quit=true;
      }
    } else if (arg == L"--kerr") {
      SetKerrMode(true);
    } else if (arg == L"--kerr-capture" && i + 1 < argc) {
      std::wstring dir = argv[++i];
      quit = true;
      if (!m_kerrAvailable) { code = 2; continue; }
      CreateDirectoryW(dir.c_str(), nullptr);
      struct Job { const wchar_t* name; double a; bool disk; } jobs[] = {
        { L"s0.bin", 0.0, false }, { L"s94.bin", 0.94, false }, { L"disk.bin", 0.94, true } };
      for (const Job& j : jobs) {
        KerrRenderer::Pose p; p.a = j.a; p.inclDeg = 74.0;
        std::string err;
        if (!m_kerr.Capture(dir + L"\\" + j.name, p, j.disk, 960, 540, &err)) {
          OutputDebugStringA(("Kerr capture failed: " + err + "\n").c_str()); code = 2;
        }
      }
    } else if (arg == L"--kerr-capture-pose" && i + 4 < argc) {
      std::wstring file = argv[i + 1];
      KerrRenderer::Pose p; p.a = _wtof(argv[i + 2]); p.inclDeg = _wtof(argv[i + 3]);
      bool disk = _wtoi(argv[i + 4]) != 0;
      i += 4;
      UINT w = 960, h = 540;
      if (i + 2 < argc && argv[i + 1][0] != L'-') { w = _wtoi(argv[i + 1]); h = _wtoi(argv[i + 2]); i += 2; }
      quit = true;
      // supported range: 0 <= a < 1 (horizon exists), camera off the axis, sensible image size
      if (!(p.a >= 0.0 && p.a < 1.0 && p.inclDeg > 0.0 && p.inclDeg < 180.0 && w >= 8 && h >= 8 && w <= 16384 && h <= 16384)) {
        OutputDebugStringA("Kerr capture: pose or size out of range\n"); code = 2; continue;
      }
      std::string err;
      if (!m_kerrAvailable || !m_kerr.Capture(file, p, disk, w, h, &err)) {
        OutputDebugStringA(("Kerr capture failed: " + err + "\n").c_str()); code = 2;
      }
    } else if (arg == L"--kerr-shots" && i + 1 < argc) {
      std::wstring dir = argv[++i];
      quit = true;
      if (!m_kerrAvailable) { code = 2; continue; }
      CreateDirectoryW(dir.c_str(), nullptr);
      using KR = KerrRenderer;
      struct ShotJob { const wchar_t* name; KR::View view; double a, incl, phase; bool em; } shots[] = {
        { L"main.bmp", KR::ViewMain, 0.94, 74, 3.8, true },
        { L"main_frozen.bmp", KR::ViewMain, 0.94, 74, 3.8, false },
        { L"main_phase0.bmp", KR::ViewMain, 0.94, 74, 0.0, true },
        { L"grid.bmp", KR::ViewSkyGrid, 0.94, 74, 3.8, true },
        { L"g.bmp", KR::ViewRedshift, 0.94, 74, 3.8, true },
        { L"dt.bmp", KR::ViewDelay, 0.94, 74, 3.8, true },
        { L"grid_a0.bmp", KR::ViewSkyGrid, 0.0, 74, 3.8, true },
        { L"main_a0.bmp", KR::ViewMain, 0.0, 74, 3.8, true },
        { L"main_a99_i89.bmp", KR::ViewMain, 0.99, 89, 3.8, true },
        { L"main_a99_i3.bmp", KR::ViewMain, 0.99, 3, 3.8, true },
        { L"grid_a99_i3.bmp", KR::ViewSkyGrid, 0.99, 3, 3.8, true },
        { L"g_a99_i89.bmp", KR::ViewRedshift, 0.99, 89, 3.8, true } };
      for (const ShotJob& s : shots) {
        KR::Shot shot; shot.view = s.view; shot.pose.a = s.a; shot.pose.inclDeg = s.incl;
        shot.phase = s.phase; shot.emissionTime = s.em;
        std::string err;
        if (!m_kerr.Snapshot(dir + L"\\" + s.name, shot, &err)) {
          OutputDebugStringA(("Kerr snapshot failed: " + err + "\n").c_str()); code = 2;
        }
      }
    } else if (arg == L"--kerr-selftest" && i + 1 < argc) {
      m_selfTestDir = argv[++i];
      if (!m_kerrAvailable) { quit = true; code = 2; continue; }
      CreateDirectoryW(m_selfTestDir.c_str(), nullptr);
      auto press = [&](UINT8 k, int hold, int after) {
        m_selfTest.push_back({ hold, k, true });
        m_selfTest.push_back({ after, k, false });
      };
      press('K', 1, 5);                                   // into Kerr mode
      for (int cycle = 0; cycle < 12; ++cycle) {
        press('2', 1, 3);                                 // sky grid (disk off -> invalidation)
        press(VK_RIGHT, 12, 2);                           // spin up
        press('3', 1, 3);                                 // g view (disk on again)
        press(VK_UP, 12, 2);                              // inclination up
        press('4', 1, 2);
        press(VK_DOWN, 25, 2);                            // inclination down
        press('P', 1, 2); press('T', 1, 2); press('O', 1, 2);
        press('1', 1, 2);
        press('K', 1, 4);                                 // back to the original DXR scene ...
        press('W', 3, 2);                                 // ... where keys go to the player
        press('K', 1, 3);                                 // and into Kerr mode again
        if (cycle % 3 == 2) press('R', 1, 2);            // reference pose
      }
      press('P', 1, 1); press('T', 1, 1); press('O', 1, 1);
      press('R', 1, 12);                                  // reference pose; let all 8 layers fill
    } else if (arg == L"--kerr-bench" && i + 1 < argc) {
      std::wstring dir = argv[++i];
      if (!m_kerrAvailable) { quit = true; code = 2; continue; }
      CreateDirectoryW(dir.c_str(), nullptr);
      SetKerrMode(true);
      m_kerr.StartBench(dir);
    }
  }
  LocalFree(argv);
  DrainD3DMessages();
  if (quit) { m_quitCode = code; PostQuitMessage(code); }
  m_lastFrameEnd = std::chrono::high_resolution_clock::now();
}

void D3D12HelloTriangle::SetKerrMode(bool on) {
  if (on && !m_kerrAvailable) return;
  if (on == m_kerrMode) return;
  if (on && !m_kerr.EnsureResources(&m_kerrError)) {
    OutputDebugStringA(("Kerr mode unavailable: " + m_kerrError + "\n").c_str());
    return;
  }
  m_kerrMode = on;
  m_camera->ReleaseAllKeys();
  m_kerr.ReleaseKeys();
  // the DXR accumulation restarts cleanly when returning to the original scene
  m_frameBuffer.frameIndex = 0;
  m_frameBuffer.cameraMoved = true;
}

//-----------------------------------------------------------------------------
// Copy an upload-heap buffer into a new default-heap (video memory) buffer.
// Upload heaps live in system memory and are read across PCIe; data that is
// read on every ray hit (SBT records, materials) belongs in video memory.
// Must be called while the command list is closed and the GPU is idle.
//
ComPtr<ID3D12Resource> D3D12HelloTriangle::CopyToDefaultHeap(
    ID3D12Resource *uploadBuffer, D3D12_RESOURCE_STATES finalState) {
  D3D12_RESOURCE_DESC desc = uploadBuffer->GetDesc();
  ComPtr<ID3D12Resource> gpuBuffer;
  ThrowIfFailed(m_device->CreateCommittedResource(
      &nv_helpers_dx12::kDefaultHeapProps, D3D12_HEAP_FLAG_NONE, &desc,
      D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&gpuBuffer)));

  ThrowIfFailed(m_commandAllocator->Reset());
  ThrowIfFailed(m_commandList->Reset(m_commandAllocator.Get(), nullptr));
  m_commandList->ResourceBarrier(1, &CD3DX12_RESOURCE_BARRIER::Transition(
      gpuBuffer.Get(), D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_COPY_DEST));
  m_commandList->CopyResource(gpuBuffer.Get(), uploadBuffer);
  m_commandList->ResourceBarrier(1, &CD3DX12_RESOURCE_BARRIER::Transition(
      gpuBuffer.Get(), D3D12_RESOURCE_STATE_COPY_DEST, finalState));
  ThrowIfFailed(m_commandList->Close());
  ID3D12CommandList *lists[] = {m_commandList.Get()};
  m_commandQueue->ExecuteCommandLists(1, lists);
  WaitForPreviousFrame(); // the upload buffer may be released afterwards
  return gpuBuffer;
}

void D3D12HelloTriangle::MoveStaticBuffersToDefaultHeap() {
  // Shader binding table: read for every TraceRay / hit / miss.
  m_sbtStorage = CopyToDefaultHeap(
      m_sbtStorage.Get(), D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);

  // Materials: read in every closest-hit shader. Re-point the SRV (heap slot
  // 4, see CreateShaderResourceHeap) to the video-memory copy.
  m_materialBufferGPU = CopyToDefaultHeap(
      BaseObjectClass::m_materialBuffer.Get(),
      D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);

  D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
  srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
  srvDesc.Format = DXGI_FORMAT_UNKNOWN;
  srvDesc.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
  srvDesc.Buffer.NumElements = BaseObjectClass::totalInstanceCount;
  srvDesc.Buffer.StructureByteStride = sizeof(Material);
  srvDesc.Buffer.Flags = D3D12_BUFFER_SRV_FLAG_NONE;
  D3D12_CPU_DESCRIPTOR_HANDLE handle = m_srvUavHeap->GetCPUDescriptorHandleForHeapStart();
  handle.ptr += 4 * m_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
  m_device->CreateShaderResourceView(m_materialBufferGPU.Get(), &srvDesc, handle);
}

// Load the rendering pipeline dependencies.
void D3D12HelloTriangle::LoadPipeline() {
  UINT dxgiFactoryFlags = 0;



#if defined(_DEBUG)
  // Enable the debug layer (requires the Graphics Tools "optional feature").
  // NOTE: Enabling the debug layer after m_device creation will invalidate the
  // active m_device.
  {
    ComPtr<ID3D12Debug> debugController;
    if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debugController)))) {
      debugController->EnableDebugLayer();

      // Optional GPU-based validation (very slow): set the environment
      // variable MAMAS_GPU_VALIDATION=1 before starting the program.
      char gbv[8] = {};
      if (GetEnvironmentVariableA("MAMAS_GPU_VALIDATION", gbv, sizeof(gbv)) > 0 && gbv[0] == '1') {
        ComPtr<ID3D12Debug1> debugController1;
        if (SUCCEEDED(debugController.As(&debugController1))) {
          debugController1->SetEnableGPUBasedValidation(TRUE);
          OutputDebugStringA("MAMAsRTRT: GPU-based validation enabled\n");
        }
      }

      // Enable additional debug layers.
      dxgiFactoryFlags |= DXGI_CREATE_FACTORY_DEBUG;
    }
  }
#endif

  ComPtr<IDXGIFactory4> factory;
  ThrowIfFailed(CreateDXGIFactory2(dxgiFactoryFlags, IID_PPV_ARGS(&factory)));

  if (m_useWarpDevice) {
    ComPtr<IDXGIAdapter> warpAdapter;
    ThrowIfFailed(factory->EnumWarpAdapter(IID_PPV_ARGS(&warpAdapter)));

    ThrowIfFailed(D3D12CreateDevice(warpAdapter.Get(), D3D_FEATURE_LEVEL_11_0,
                                    IID_PPV_ARGS(&m_device)));
  } else {
    ComPtr<IDXGIAdapter1> hardwareAdapter;
    GetHardwareAdapter(factory.Get(), &hardwareAdapter);

    ThrowIfFailed(D3D12CreateDevice(hardwareAdapter.Get(),
                                    D3D_FEATURE_LEVEL_11_0,
                                    IID_PPV_ARGS(&m_device)));
  }

#if defined(_DEBUG)
  {
    char logPath[MAX_PATH] = {};
    if (GetEnvironmentVariableA("MAMAS_D3D_LOG", logPath, MAX_PATH) > 0) {
      m_d3dLogPath = logPath;
      FILE* f = nullptr;
      if (fopen_s(&f, m_d3dLogPath.c_str(), "w") == 0 && f) { fprintf(f, "D3D12 debug layer messages\n"); fclose(f); }
    }
  }
#endif

  // Describe and create the command queue.
  D3D12_COMMAND_QUEUE_DESC queueDesc = {};
  queueDesc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;
  queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;

  ThrowIfFailed(
      m_device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&m_commandQueue)));

  // Describe and create the swap chain.
  // Borderless fullscreen window on the primary monitor. Exclusive fullscreen
  // (SetFullscreenState) was dropped: it is left automatically as soon as the
  // window loses focus (e.g. a click on another monitor), after which every
  // Present failed with DXGI ERROR #117 and the program crashed. With the flip
  // model a borderless window is just as fast and survives focus changes.
  m_width = m_screenWidth;
  m_height = m_screenHeight;

  DXGI_SWAP_CHAIN_DESC1 swapChainDesc = {};
  swapChainDesc.BufferCount = FrameCount;
  swapChainDesc.Width = m_width;
  swapChainDesc.Height = m_height;
  swapChainDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  swapChainDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
  swapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
  swapChainDesc.SampleDesc.Count = 1;

  // Allow presenting without waiting for VSync (tearing) when the system
  // supports it, so the frame rate is not capped at the monitor refresh rate.
  {
    ComPtr<IDXGIFactory5> factory5;
    BOOL allowTearing = FALSE;
    if (SUCCEEDED(factory.As(&factory5)) &&
        SUCCEEDED(factory5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING,
                                                &allowTearing, sizeof(allowTearing))))
      m_tearingSupported = allowTearing == TRUE;
  }
  swapChainDesc.Flags = m_tearingSupported ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0;

  ComPtr<IDXGISwapChain1> swapChain;
  ThrowIfFailed(factory->CreateSwapChainForHwnd(
      m_commandQueue.Get(), // Swap chain needs the queue so that it can force a
                            // flush on it.
      Win32Application::GetHwnd(), &swapChainDesc, nullptr, nullptr,
      &swapChain));
  // FULLSCREEN START - borderless window covering the primary monitor.
  SetWindowLongPtr(Win32Application::GetHwnd(), GWL_STYLE, WS_POPUP);
  SetWindowPos(Win32Application::GetHwnd(), HWND_TOP, 0, 0, m_screenWidth, m_screenHeight, SWP_NOZORDER | SWP_FRAMECHANGED | SWP_SHOWWINDOW);

  // This sample does not support fullscreen transitions.
  ThrowIfFailed(factory->MakeWindowAssociation(Win32Application::GetHwnd(),
                                               DXGI_MWA_NO_ALT_ENTER));
  // FULLSCREEN END


  ThrowIfFailed(swapChain.As(&m_swapChain));
  m_frameIndex = m_swapChain->GetCurrentBackBufferIndex();

  // Create descriptor heaps.
  {
    // Describe and create a render target view (RTV) descriptor heap.
    D3D12_DESCRIPTOR_HEAP_DESC rtvHeapDesc = {};
    rtvHeapDesc.NumDescriptors = FrameCount;
    rtvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    rtvHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
    ThrowIfFailed(
        m_device->CreateDescriptorHeap(&rtvHeapDesc, IID_PPV_ARGS(&m_rtvHeap)));

    m_rtvDescriptorSize = m_device->GetDescriptorHandleIncrementSize(
        D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
  }

  // Create frame resources.
  {
    CD3DX12_CPU_DESCRIPTOR_HANDLE rtvHandle(
        m_rtvHeap->GetCPUDescriptorHandleForHeapStart());

    // Create a RTV for each frame.
    for (UINT n = 0; n < FrameCount; n++) {
      ThrowIfFailed(
          m_swapChain->GetBuffer(n, IID_PPV_ARGS(&m_renderTargets[n])));
      m_device->CreateRenderTargetView(m_renderTargets[n].Get(), nullptr,
                                       rtvHandle);
      rtvHandle.Offset(1, m_rtvDescriptorSize);
    }
  }

  ThrowIfFailed(m_device->CreateCommandAllocator(
      D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&m_commandAllocator)));

  // #DXR Extra: Depth Buffering
  // The original sample does not support depth buffering, so we need to
  // allocate a depth buffer, and later bind it before rasterization
  CreateDepthBuffer();
}

// Load the sample assets.
void D3D12HelloTriangle::LoadAssets() {
  // Create an empty root signature.
  {
    // #DXR Extra: Perspective Camera
    // The root signature describes which data is accessed by the shader. The
    // camera matrices are held in a constant buffer, itself referenced the
    // heap. To do this we reference a range in the heap, and use that range as
    // the sole parameter of the shader. The camera buffer is associated in the
    // index 0, making it accessible in the shader in the b0 register.
    CD3DX12_ROOT_PARAMETER constantParameter;
    CD3DX12_DESCRIPTOR_RANGE range;
    range.Init(D3D12_DESCRIPTOR_RANGE_TYPE_CBV, 1, 0);
    constantParameter.InitAsDescriptorTable(1, &range,
                                            D3D12_SHADER_VISIBILITY_ALL);

    // #DXR Extra - Refitting
    // Per-instance properties buffer
    CD3DX12_ROOT_PARAMETER matricesParameter;
    CD3DX12_DESCRIPTOR_RANGE matricesRange;
    matricesRange.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1 /* desc count*/,
                       0 /*register*/, 0 /*space*/, 1 /*heap slot*/);
    matricesParameter.InitAsDescriptorTable(1, &matricesRange,
                                            D3D12_SHADER_VISIBILITY_ALL);

    // #DXR Extra - Refitting
    // Per-instance properties index for the current geometry
    CD3DX12_ROOT_PARAMETER indexParameter;
    indexParameter.InitAsConstants(1 /*value count*/, 1 /*register*/);

    // #DXR Extra - Refitting
    std::vector<CD3DX12_ROOT_PARAMETER> params = {
        constantParameter, matricesParameter, indexParameter};

    CD3DX12_ROOT_SIGNATURE_DESC rootSignatureDesc;
    rootSignatureDesc.Init(
        static_cast<UINT>(params.size()), params.data(), 0, nullptr,
        D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);

    ComPtr<ID3DBlob> signature;
    ComPtr<ID3DBlob> error;
    ThrowIfFailed(D3D12SerializeRootSignature(
        &rootSignatureDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signature, &error));
    ThrowIfFailed(m_device->CreateRootSignature(
        0, signature->GetBufferPointer(), signature->GetBufferSize(),
        IID_PPV_ARGS(&m_rootSignature)));
  }

  // Create the pipeline state, which includes compiling and loading shaders.
  {
    ComPtr<ID3DBlob> vertexShader;
    ComPtr<ID3DBlob> pixelShader;

#if defined(_DEBUG)
    // Enable better shader debugging with the graphics debugging tools.
    UINT compileFlags = D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#else
    UINT compileFlags = 0;
#endif

    ThrowIfFailed(D3DCompileFromFile(GetAssetFullPath(L"shaders.hlsl").c_str(),
                                     nullptr, nullptr, "VSMain", "vs_5_0",
                                     compileFlags, 0, &vertexShader, nullptr));
    ThrowIfFailed(D3DCompileFromFile(GetAssetFullPath(L"shaders.hlsl").c_str(),
                                     nullptr, nullptr, "PSMain", "ps_5_0",
                                     compileFlags, 0, &pixelShader, nullptr));

    // Define the vertex input layout.
    D3D12_INPUT_ELEMENT_DESC inputElementDescs[] = {
		// SemanticName, SemanticIndex, Format, InputSlot, AlignedByteOffset, InputSlotClass, InstanceDataStepRate
		{"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
		{"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
		{"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 28, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
		{"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 40, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
		{"TANGENT", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 48, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
		{"BINORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 60, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0}
		};

    // Describe and create the graphics pipeline state object (PSO).
    D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc = {};
    psoDesc.InputLayout = {inputElementDescs, _countof(inputElementDescs)};
    psoDesc.pRootSignature = m_rootSignature.Get();
    psoDesc.VS = CD3DX12_SHADER_BYTECODE(vertexShader.Get());
    psoDesc.PS = CD3DX12_SHADER_BYTECODE(pixelShader.Get());
    psoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
    psoDesc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
    psoDesc.DepthStencilState.DepthEnable = FALSE;
    psoDesc.DepthStencilState.StencilEnable = FALSE;
    psoDesc.SampleMask = UINT_MAX;
    psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    psoDesc.NumRenderTargets = 1;
    psoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
    psoDesc.SampleDesc.Count = 1;
    // #DXR Extra: Depth Buffering
    // Add support for depth testing, using a 32-bit floating-point depth buffer
    psoDesc.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
    psoDesc.DSVFormat = DXGI_FORMAT_D32_FLOAT;

    // #DXR Extra - Refitting
    psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;

    ThrowIfFailed(m_device->CreateGraphicsPipelineState(
        &psoDesc, IID_PPV_ARGS(&m_pipelineState)));
  }

  // Create the command list.
  ThrowIfFailed(m_device->CreateCommandList(
      0, D3D12_COMMAND_LIST_TYPE_DIRECT, m_commandAllocator.Get(),
      m_pipelineState.Get(), IID_PPV_ARGS(&m_commandList)));

  // Create the vertex buffer.
  {
    // Define the geometry for a triangle.
    Vertex triangleVertices[] = {
        {{std::sqrtf(8.f / 9.f), 0.f, -1.f / 3.f}, {1.f, 0.f, 0.f, 1.f}},
        {{-std::sqrtf(2.f / 9.f), std::sqrtf(2.f / 3.f), -1.f / 3.f},
         {0.f, 1.f, 0.f, 1.f}},
        {{-std::sqrtf(2.f / 9.f), -std::sqrtf(2.f / 3.f), -1.f / 3.f},
         {0.f, 0.f, 1.f, 1.f}},
        {{0.f, 0.f, 1.f}, {1, 0, 1, 1}}};

    const UINT vertexBufferSize = sizeof(triangleVertices);

    // Note: using upload heaps to transfer static data like vert buffers is not
    // recommended. Every time the GPU needs it, the upload heap will be
    // marshalled over. Please read up on Default Heap usage. An upload heap is
    // used here for code simplicity and because there are very few verts to
    // actually transfer.
    ThrowIfFailed(m_device->CreateCommittedResource(
        &CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_UPLOAD), D3D12_HEAP_FLAG_NONE,
        &CD3DX12_RESOURCE_DESC::Buffer(vertexBufferSize),
        D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
        IID_PPV_ARGS(&m_vertexBuffer)));

    // Copy the triangle data to the vertex buffer.
    UINT8 *pVertexDataBegin;
    CD3DX12_RANGE readRange(
        0, 0); // We do not intend to read from this resource on the CPU.
    ThrowIfFailed(m_vertexBuffer->Map(
        0, &readRange, reinterpret_cast<void **>(&pVertexDataBegin)));
    memcpy(pVertexDataBegin, triangleVertices, sizeof(triangleVertices));
    m_vertexBuffer->Unmap(0, nullptr);

    // Initialize the vertex buffer view.
    m_vertexBufferView.BufferLocation = m_vertexBuffer->GetGPUVirtualAddress();
    m_vertexBufferView.StrideInBytes = sizeof(Vertex);
    m_vertexBufferView.SizeInBytes = vertexBufferSize;

    // #DXR Extra: Indexed Geometry
    CreateMengerSpongeVB();
    CreateSphere(0.2f, 100u, 100u);

    //----------------------------------------------------------------------------------------------
    // Indices
    std::vector<UINT> indices = {0, 1, 2, 0, 3, 1, 0, 2, 3, 1, 3, 2};
    const UINT indexBufferSize =
        static_cast<UINT>(indices.size()) * sizeof(UINT);

    CD3DX12_HEAP_PROPERTIES heapProperty =
        CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_UPLOAD);
    CD3DX12_RESOURCE_DESC bufferResource =
        CD3DX12_RESOURCE_DESC::Buffer(indexBufferSize);
    ThrowIfFailed(m_device->CreateCommittedResource(
        &heapProperty, D3D12_HEAP_FLAG_NONE, &bufferResource, //
        D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
        IID_PPV_ARGS(&m_indexBuffer)));

    // Copy the triangle data to the index buffer.
    UINT8 *pIndexDataBegin;
    ThrowIfFailed(m_indexBuffer->Map(
        0, &readRange, reinterpret_cast<void **>(&pIndexDataBegin)));
    memcpy(pIndexDataBegin, indices.data(), indexBufferSize);
    m_indexBuffer->Unmap(0, nullptr);

    // Initialize the index buffer view.
    m_indexBufferView.BufferLocation = m_indexBuffer->GetGPUVirtualAddress();
    m_indexBufferView.Format = DXGI_FORMAT_R32_UINT;
    m_indexBufferView.SizeInBytes = indexBufferSize;

    // #DXR - Per Instance
    // Create a vertex buffer for a ground plane, similarly to the triangle
    // definition above
    CreatePlaneVB();
  }

  // Create synchronization objects and wait until assets have been uploaded to
  // the GPU.
  {
    ThrowIfFailed(m_device->CreateFence(0, D3D12_FENCE_FLAG_NONE,
                                        IID_PPV_ARGS(&m_fence)));
    m_fenceValue = 1;

    // Create an event handle to use for frame synchronization.
    m_fenceEvent = CreateEvent(nullptr, FALSE, FALSE, nullptr);
    if (m_fenceEvent == nullptr) {
      ThrowIfFailed(HRESULT_FROM_WIN32(GetLastError()));
    }

    // Wait for the command list to execute; we are reusing the same command
    // list in our main loop but for now, we just want to wait for setup to
    // complete before continuing.
    WaitForPreviousFrame();
  }
}

// Update frame-based values.
void D3D12HelloTriangle::OnUpdate() {
	auto currentTime = std::chrono::high_resolution_clock::now();
	float elapsedTime = std::chrono::duration<float, std::chrono::seconds::period>(
		currentTime - startTime).count();
	// Player physics + camera effects. Restart the accumulation only when the
	// rendered view actually changed.
	if (m_kerrMode) {
		m_kerr.Update(elapsedTime - m_scene.elapsedTime);
	} else if (m_camera->Update(elapsedTime - m_scene.elapsedTime)) {
        field.frame=0;
		m_frameBuffer.cameraMoved = true;
		m_frameBuffer.frameIndex = 0;
	}
	// Update the SceneConstantBuffer
	m_scene.elapsedTime = elapsedTime;

	m_scene.lightPosition = XMFLOAT4(2.0f, 20.0f, 2.f, 1.0f);
  // #DXR Extra: Perspective Camera
  UpdateCameraBuffer();
  UpdateSceneConstantBuffer();
  // Instances and materials are static: they are uploaded once in OnInit
  // (MoveStaticBuffersToDefaultHeap) instead of every frame.
  //m_instances[2].second *= XMMatrixTranslation(sin(elapsedTime/100.f) * 5.0f, 0.0f, 0.0f);
  // #DXR Extra - Refitting
  // Increment the time counter at each frame, and update the corresponding
  // instance matrix of the first triangle to animate its position
  m_time++;
  m_frameBuffer.frameIndex++;
  UpdateFrameIndexConstantBuffer();
 /* m_instances[0].second =
      XMMatrixRotationAxis({0.f, 1.f, 0.f},
                           static_cast<float>(m_time) / 50.0f) *
      XMMatrixTranslation(0.f, 0.1f * cosf(m_time / 20.f), 0.f);*/
  m_frameBuffer.cameraMoved = false;

}

// Render the scene.
void D3D12HelloTriangle::OnRender() {
  // Record all the commands we need to render the scene into the command list.
  if(m_quitCode>=0) return;
  if(field.active && !m_kerrMode) field.Draw(*m_camera,m_renderTargets[m_frameIndex].Get());
  else {
  PopulateCommandList();

  // Execute the command list.
  ID3D12CommandList *ppCommandLists[] = {m_commandList.Get()};
  m_commandQueue->ExecuteCommandLists(_countof(ppCommandLists), ppCommandLists);

  }
  auto presentStart=std::chrono::steady_clock::now();
  ThrowIfFailed(m_swapChain->Present(0, m_tearingSupported ? DXGI_PRESENT_ALLOW_TEARING : 0)); // uncapped: no VSync wait
  presentMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-presentStart).count();

  WaitForPreviousFrame();

  DrainD3DMessages();
  SelfTestTick();
  auto frameEnd = std::chrono::high_resolution_clock::now();
  double cpuFrameMs = std::chrono::duration<double, std::milli>(frameEnd - m_lastFrameEnd).count();
  m_lastFrameEnd = frameEnd;
  if (m_kerrMode) {
    m_kerr.AfterFrame(cpuFrameMs);
    if (m_kerr.BenchFinished() && m_quitCode < 0) {
      m_quitCode = m_kerr.BenchExitCode();
      PostQuitMessage(m_quitCode);
    }
  }

  // FPS counter: window title + debug output, updated once per second.
  static auto statsStart = std::chrono::high_resolution_clock::now();
  static UINT statsFrames = 0;
  ++statsFrames;
  auto now = std::chrono::high_resolution_clock::now();
  double elapsed = std::chrono::duration<double>(now - statsStart).count();
  if (elapsed >= 1.0) {
    double fps = statsFrames / elapsed;
    wchar_t title[160];
    swprintf_s(title, L"MAMAsRTRT - %.1f FPS (%.1f ms) - %u frames accumulated",
               fps, 1000.0 / fps, static_cast<UINT>(m_frameBuffer.frameIndex));
    if (m_kerrMode) SetWindowTextW(Win32Application::GetHwnd(), m_kerr.Title(fps).c_str());
    else if(field.active) SetWindowTextW(Win32Application::GetHwnd(),field.Title().c_str());
    else { wcscat_s(title,L" | J field / K Kerr"); SetWindowTextW(Win32Application::GetHwnd(), title); }
    char line[512];
    sprintf_s(line, "MAMAsRTRT stats: %.1f FPS, %.1f ms, accumulated %u | %s\n",
              fps, 1000.0 / fps, static_cast<UINT>(m_frameBuffer.frameIndex),
              m_kerrMode ? m_kerr.StatsLine().c_str() : m_camera->GetDebugState().c_str());
    OutputDebugStringA(line);
    statsStart = now;
    statsFrames = 0;
  }
}

void D3D12HelloTriangle::OnDestroy() {
  // Ensure that the GPU is no longer referencing resources that are about to be
  // cleaned up by the destructor.
	m_swapChain->SetFullscreenState(FALSE, nullptr); // FALSE to exit full-screen

  WaitForPreviousFrame();
  DrainD3DMessages(true);

  CloseHandle(m_fenceEvent);
}

// Copies all stored debug-layer messages into the log file (no-op without MAMAS_D3D_LOG).
void D3D12HelloTriangle::DrainD3DMessages(bool final) {
  if (m_d3dLogPath.empty()) return;
  ComPtr<ID3D12InfoQueue> iq;
  if (FAILED(m_device.As(&iq))) return;
  UINT64 n = iq->GetNumStoredMessages();
  FILE* f = nullptr;
  if (fopen_s(&f, m_d3dLogPath.c_str(), "a") != 0 || !f) return;
  static const char* sev[] = { "CORRUPTION", "ERROR", "WARNING", "INFO", "MESSAGE" };
  for (UINT64 i = 0; i < n; ++i) {
    SIZE_T len = 0;
    if (FAILED(iq->GetMessage(i, nullptr, &len))) continue;
    std::vector<char> buf(len);
    auto* msg = reinterpret_cast<D3D12_MESSAGE*>(buf.data());
    if (FAILED(iq->GetMessage(i, msg, &len))) continue;
    UINT s = static_cast<UINT>(msg->Severity) < 5 ? static_cast<UINT>(msg->Severity) : 4;
    ++m_d3dMsgCount[s];
    fprintf(f, "[%s] id=%d %s\n", sev[s], static_cast<int>(msg->ID), msg->pDescription);
  }
  iq->ClearStoredMessages();
  if (final)
    fprintf(f, "summary: corruption=%llu error=%llu warning=%llu info=%llu message=%llu\n", m_d3dMsgCount[0],
            m_d3dMsgCount[1], m_d3dMsgCount[2], m_d3dMsgCount[3], m_d3dMsgCount[4]);
  fclose(f);
}

void D3D12HelloTriangle::SelfTestTick() {
  if (m_selfTest.empty() || m_quitCode >= 0) return;
  if (m_selfTestWait > 0) { --m_selfTestWait; return; }
  while (m_selfTestPos < m_selfTest.size()) {
    const SelfTestStep& s = m_selfTest[m_selfTestPos++];
    if (s.down) OnKeyDown(s.key); else OnKeyUp(s.key);
    if (s.frames > 0) { m_selfTestWait = s.frames; return; }
  }
  // script finished: Kerr mode on, reference pose, all layers filled
  std::string report;
  long long bad = m_kerrMode ? m_kerr.VerifyCacheAgainstRecompute(&report) : -1;
  FILE* f = nullptr;
  std::wstring path = m_selfTestDir + L"\\kerr-selftest.txt";
  if (_wfopen_s(&f, path.c_str(), L"w") == 0 && f) {
    const KerrRenderer::Pose& p = m_kerr.CurrentPose();
    fprintf(f, "steps executed: %zu\nkerr mode at end: %d\npose at end: a=%.6f incl=%.6f (reference 0.94 / 74)\nlayers: %u\n%s\n",
            m_selfTestPos, m_kerrMode ? 1 : 0, p.a, p.inclDeg, m_kerr.ValidLayers(), report.c_str());
    fclose(f);
  }
  m_quitCode = (bad == 0 && m_kerrMode) ? 0 : 1;
  m_selfTest.clear();
  PostQuitMessage(m_quitCode);
}

void D3D12HelloTriangle::PopulateCommandList() {
  // Command list allocators can only be reset when the associated
  // command lists have finished execution on the GPU; apps should use
  // fences to determine GPU execution progress.
  ThrowIfFailed(m_commandAllocator->Reset());

  // However, when ExecuteCommandList() is called on a particular command
  // list, that command list can then be reset at any time and must be before
  // re-recording.
  ThrowIfFailed(
      m_commandList->Reset(m_commandAllocator.Get(), m_pipelineState.Get()));

  // Set necessary state.
  if(dxrTimes) m_commandList->EndQuery(dxrTimes.Get(),D3D12_QUERY_TYPE_TIMESTAMP,0);
  m_commandList->SetGraphicsRootSignature(m_rootSignature.Get());
  m_commandList->RSSetViewports(1, &m_viewport);
  m_commandList->RSSetScissorRects(1, &m_scissorRect);

  // Indicate that the back buffer will be used as a render target.
  m_commandList->ResourceBarrier(1, &CD3DX12_RESOURCE_BARRIER::Transition(
                                        m_renderTargets[m_frameIndex].Get(),
                                        D3D12_RESOURCE_STATE_PRESENT,
                                        D3D12_RESOURCE_STATE_RENDER_TARGET));

  CD3DX12_CPU_DESCRIPTOR_HANDLE rtvHandle(
      m_rtvHeap->GetCPUDescriptorHandleForHeapStart(), m_frameIndex,
      m_rtvDescriptorSize);
  // #DXR Extra: Depth Buffering
  // Bind the depth buffer as a render target
  CD3DX12_CPU_DESCRIPTOR_HANDLE dsvHandle(
      m_dsvHeap->GetCPUDescriptorHandleForHeapStart());

  m_commandList->OMSetRenderTargets(1, &rtvHandle, FALSE, &dsvHandle);

 
    // The scene is static, so the top-level acceleration structure built in
    // CreateAccelerationStructures() stays valid: no per-frame refit. If
    // instances ever move again: build it with allowUpdate = true in
    // CreateTopLevelAS and call CreateTopLevelAS(m_instances, true) here.
    // #DXR
    // Bind the descriptor heap giving access to the top-level acceleration
    // structure, as well as the raytracing output
  if (m_kerrMode) {
    // Kerr mode: compute path with its own descriptor heap; the DXR resources are untouched.
    m_kerr.Record(m_commandList.Get(), m_renderTargets[m_frameIndex].Get());
  } else {
    std::vector<ID3D12DescriptorHeap *> heaps = {m_srvUavHeap.Get()};
    m_commandList->SetDescriptorHeaps(static_cast<UINT>(heaps.size()),
                                      heaps.data());

    // On the last frame, the raytracing output was used as a copy source, to
    // copy its contents into the render target. Now we need to transition it to
    // a UAV so that the shaders can write in it.
    CD3DX12_RESOURCE_BARRIER transition = CD3DX12_RESOURCE_BARRIER::Transition(
        m_outputResource.Get(), D3D12_RESOURCE_STATE_COPY_SOURCE,
        D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    m_commandList->ResourceBarrier(1, &transition);

    // Setup the raytracing task
    D3D12_DISPATCH_RAYS_DESC desc = {};
    // The layout of the SBT is as follows: ray generation shader, miss
    // shaders, hit groups. As described in the CreateShaderBindingTable method,
    // all SBT entries of a given type have the same size to allow a fixed
    // stride.

    // The ray generation shaders are always at the beginning of the SBT.
    uint32_t rayGenerationSectionSizeInBytes =
        m_sbtHelper.GetRayGenSectionSize();
    desc.RayGenerationShaderRecord.StartAddress =
        m_sbtStorage->GetGPUVirtualAddress();
    desc.RayGenerationShaderRecord.SizeInBytes =
        rayGenerationSectionSizeInBytes;

    // The miss shaders are in the second SBT section, right after the ray
    // generation shader. We have one miss shader for the camera rays and one
    // for the shadow rays, so this section has a size of 2*m_sbtEntrySize. We
    // also indicate the stride between the two miss shaders, which is the size
    // of a SBT entry
    uint32_t missSectionSizeInBytes = m_sbtHelper.GetMissSectionSize();
    desc.MissShaderTable.StartAddress =
        m_sbtStorage->GetGPUVirtualAddress() + rayGenerationSectionSizeInBytes;
    desc.MissShaderTable.SizeInBytes = missSectionSizeInBytes;
    desc.MissShaderTable.StrideInBytes = m_sbtHelper.GetMissEntrySize();

    // The hit groups section start after the miss shaders. In this sample we
    // have one 1 hit group for the triangle
    uint32_t hitGroupsSectionSize = m_sbtHelper.GetHitGroupSectionSize();
    desc.HitGroupTable.StartAddress = m_sbtStorage->GetGPUVirtualAddress() +
                                      rayGenerationSectionSizeInBytes +
                                      missSectionSizeInBytes;
    desc.HitGroupTable.SizeInBytes = hitGroupsSectionSize;
    desc.HitGroupTable.StrideInBytes = m_sbtHelper.GetHitGroupEntrySize();

    // Dimensions of the image to render, identical to a kernel launch dimension
    desc.Width = GetWidth();
    desc.Height = GetHeight();
    desc.Depth = 1;

    // Bind the raytracing pipeline
    m_commandList->SetPipelineState1(m_rtStateObject.Get());
    // Dispatch the rays and write to the raytracing output
    m_commandList->DispatchRays(&desc);

    // The raytracing output needs to be copied to the actual render target used
    // for display. For this, we need to transition the raytracing output from a
    // UAV to a copy source, and the render target buffer to a copy destination.
    // We can then do the actual copy, before transitioning the render target
    // buffer into a render target, that will be then used to display the image
    transition = CD3DX12_RESOURCE_BARRIER::Transition(
        m_outputResource.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
        D3D12_RESOURCE_STATE_COPY_SOURCE);
    m_commandList->ResourceBarrier(1, &transition);
    transition = CD3DX12_RESOURCE_BARRIER::Transition(
        m_renderTargets[m_frameIndex].Get(), D3D12_RESOURCE_STATE_RENDER_TARGET,
        D3D12_RESOURCE_STATE_COPY_DEST);
    m_commandList->ResourceBarrier(1, &transition);

    m_commandList->CopyResource(m_renderTargets[m_frameIndex].Get(),
                                m_outputResource.Get());

    transition = CD3DX12_RESOURCE_BARRIER::Transition(
        m_renderTargets[m_frameIndex].Get(), D3D12_RESOURCE_STATE_COPY_DEST,
        D3D12_RESOURCE_STATE_RENDER_TARGET);
    m_commandList->ResourceBarrier(1, &transition);
  }

  if(dxrTimes){
    m_commandList->EndQuery(dxrTimes.Get(),D3D12_QUERY_TYPE_TIMESTAMP,1);
    m_commandList->ResolveQueryData(dxrTimes.Get(),D3D12_QUERY_TYPE_TIMESTAMP,0,2,dxrReadback.Get(),0);
    if(saveDxr){
      auto t=m_renderTargets[m_frameIndex].Get();
      D3D12_RESOURCE_BARRIER barrier=CD3DX12_RESOURCE_BARRIER::Transition(t,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_SOURCE);
      m_commandList->ResourceBarrier(1,&barrier);
      D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{512,{DXGI_FORMAT_R8G8B8A8_UNORM,GetWidth(),GetHeight(),1,(4*GetWidth()+255)&~255u}};
      CD3DX12_TEXTURE_COPY_LOCATION to(dxrReadback.Get(),fp),from(t,0u);
      m_commandList->CopyTextureRegion(&to,0,0,0,&from,nullptr);
      std::swap(barrier.Transition.StateBefore,barrier.Transition.StateAfter);
      m_commandList->ResourceBarrier(1,&barrier);
    }
  }
  // Indicate that the back buffer will now be used to present.
  m_commandList->ResourceBarrier(1, &CD3DX12_RESOURCE_BARRIER::Transition(
                                        m_renderTargets[m_frameIndex].Get(),
                                        D3D12_RESOURCE_STATE_RENDER_TARGET,
                                        D3D12_RESOURCE_STATE_PRESENT));

  ThrowIfFailed(m_commandList->Close());
}

void D3D12HelloTriangle::WaitForPreviousFrame() {
  // WAITING FOR THE FRAME TO COMPLETE BEFORE CONTINUING IS NOT BEST PRACTICE.
  // This is code implemented as such for simplicity. The
  // D3D12HelloFrameBuffering sample illustrates how to use fences for efficient
  // resource usage and to maximize GPU utilization.

  // Signal and increment the fence value.
  const UINT64 fence = m_fenceValue;
  ThrowIfFailed(m_commandQueue->Signal(m_fence.Get(), fence));
  m_fenceValue++;

  // Wait until the previous frame is finished.
  if (m_fence->GetCompletedValue() < fence) {
    ThrowIfFailed(m_fence->SetEventOnCompletion(fence, m_fenceEvent));
    WaitForSingleObject(m_fenceEvent, INFINITE);
  }

  m_frameIndex = m_swapChain->GetCurrentBackBufferIndex();
}

void D3D12HelloTriangle::CheckRaytracingSupport() {
  D3D12_FEATURE_DATA_D3D12_OPTIONS5 options5 = {};
  ThrowIfFailed(m_device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS5,
                                              &options5, sizeof(options5)));
  if (options5.RaytracingTier < D3D12_RAYTRACING_TIER_1_0)
    throw std::runtime_error("Raytracing not supported on device");
}

//-----------------------------------------------------------------------------
//
//
void D3D12HelloTriangle::OnKeyDown(UINT8 key) {
    if(key==VK_F1 && !field.held[key]){
        field.held[key]=true;
        MessageBoxW(Win32Application::GetHwnd(),L"J  Kerr field / original DXR    K  Disk\nWASD  Walk    Shift  Run    Space  Jump    Ctrl  Crouch    F  Fly    C + wheel  Zoom    R  Respawn\n\nField: 1 / 2 / 3  Poses    G  Gravity    Left / Right  Spin    0 / 9  Presets\nV  View    U  Resolution    I  Centre ray to k2-inspect.txt    H  Overlay",L"MAMAsRTRT",MB_OK);
        return;
    }
    if(key=='J' && !field.held[key]){
        field.held[key]=true;
        if(field.active && !m_kerrMode){
            field.active=false;
            m_camera->AvoidHole({},0);
            m_frameBuffer.frameIndex=0;
            m_frameBuffer.cameraMoved=true;
        } else try { EnterField(); }
        catch(const std::exception& e){ MessageBoxA(nullptr,e.what(),"Kerr2",MB_OK); }
        return;
    }
    if(field.active && !m_kerrMode && !field.held[key]) field.Key(*m_camera,key);
    field.held[key]=true;
    if(key=='K') field.frame=0;
	if (key == 'K') {               // toggle once per press (ignore auto-repeat)
		if (!m_kerrToggleHeld) SetKerrMode(!m_kerrMode);
		m_kerrToggleHeld = true;
		return;
	}
	if (m_kerrMode) m_kerr.OnKeyDown(key);
	else m_camera->OnKeyDown(key);
}

void D3D12HelloTriangle::OnMouseWheel(int wheelDelta) {
	if (m_kerrMode) return;
	m_camera->OnMouseWheel(wheelDelta);
}

void D3D12HelloTriangle::OnFocusLost() {
    ZeroMemory(field.held,sizeof field.held);
	m_camera->ReleaseAllKeys(); // no stuck keys after Alt+Tab
	m_kerr.ReleaseKeys();
	m_kerrToggleHeld = false;   // a K released while unfocused must not block the next press
}

//-----------------------------------------------------------------------------
// Collision world for the player: all spheres (center + radius from their
// instance transform) and the ground plane.
//
void D3D12HelloTriangle::SetupPlayerWorld() {
	std::vector<FPSCamera::SphereCollider> spheres;
	for (UINT i = 0; i < m_sphere->getSphereInstanceCount(); ++i) {
		XMMATRIX t = m_sphere->getInstance(i).transform;
		FPSCamera::SphereCollider s;
		s.radius = XMVectorGetX(XMVector3Length(t.r[0])); // uniform scale = radius
		s.center = { XMVectorGetX(t.r[3]), XMVectorGetY(t.r[3]), XMVectorGetZ(t.r[3]) };
		spheres.push_back(s);
	}
	// Small blue mesh sphere near the origin (radius 0.2, see CreateSphere)
	spheres.push_back({ { 0.6f, 0.01f, 0.0f }, 0.2f });

	m_camera->SetWorld(std::move(spheres), 0.0f, m_groundMin.x, m_groundMin.y, m_groundMax.x, m_groundMax.y);
	m_camera->SetAspectRatio(static_cast<float>(m_screenWidth) / static_cast<float>(m_screenHeight));
}

void D3D12HelloTriangle::OnKeyUp(UINT8 key) {
    field.held[key]=false;
	if (key == 'K') m_kerrToggleHeld = false;
	m_kerr.OnKeyUp(key);    // key-ups go to both, so nothing can stay pressed across a toggle
	m_camera->OnKeyUp(key);
}

//-----------------------------------------------------------------------------
//
// Create a bottom-level acceleration structure based on a list of vertex
// buffers in GPU memory along with their vertex count. The build is then done
// in 3 steps: gathering the geometry, computing the sizes of the required
// buffers, and building the actual AS
//
// #DXR Extra: Indexed Geometry
D3D12HelloTriangle::AccelerationStructureBuffers
D3D12HelloTriangle::CreateBottomLevelAS(
    std::vector<std::pair<ComPtr<ID3D12Resource>, uint32_t>> vVertexBuffers,
    std::vector<std::pair<ComPtr<ID3D12Resource>, uint32_t>> vIndexBuffers) {
  nv_helpers_dx12::BottomLevelASGenerator bottomLevelAS;

  // Adding all vertex buffers and not transforming their position.
  for (size_t i = 0; i < vVertexBuffers.size(); i++) {
    // for (const auto &buffer : vVertexBuffers) {
    if (i < vIndexBuffers.size() && vIndexBuffers[i].second > 0)
      bottomLevelAS.AddVertexBuffer(vVertexBuffers[i].first.Get(), 0,
                                    vVertexBuffers[i].second, sizeof(Vertex),
                                    vIndexBuffers[i].first.Get(), 0,
                                    vIndexBuffers[i].second, nullptr, 0, true);

    else
      bottomLevelAS.AddVertexBuffer(vVertexBuffers[i].first.Get(), 0,
                                    vVertexBuffers[i].second, sizeof(Vertex), 0,
                                    0);
  }

  // The AS build requires some scratch space to store temporary information.
  // The amount of scratch memory is dependent on the scene complexity.
  UINT64 scratchSizeInBytes = 0;
  // The final AS also needs to be stored in addition to the existing vertex
  // buffers. It size is also dependent on the scene complexity.
  UINT64 resultSizeInBytes = 0;

  bottomLevelAS.ComputeASBufferSizes(m_device.Get(), false, &scratchSizeInBytes,
                                     &resultSizeInBytes);

  // Once the sizes are obtained, the application is responsible for allocating
  // the necessary buffers. Since the entire generation will be done on the GPU,
  // we can directly allocate those on the default heap
  AccelerationStructureBuffers buffers;
  buffers.pScratch = nv_helpers_dx12::CreateBuffer(
      m_device.Get(), scratchSizeInBytes,
      D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COMMON,
      nv_helpers_dx12::kDefaultHeapProps);
  buffers.pResult = nv_helpers_dx12::CreateBuffer(
      m_device.Get(), resultSizeInBytes,
      D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS,
      D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE,
      nv_helpers_dx12::kDefaultHeapProps);

  // Build the acceleration structure. Note that this call integrates a barrier
  // on the generated AS, so that it can be used to compute a top-level AS right
  // after this method.
  bottomLevelAS.Generate(m_commandList.Get(), buffers.pScratch.Get(),
                         buffers.pResult.Get(), false, nullptr);

  return buffers;
}

//-----------------------------------------------------------------------------
// Create the main acceleration structure that holds all instances of the scene.
// Similarly to the bottom-level AS generation, it is done in 3 steps: gathering
// the instances, computing the memory requirements for the AS, and building the
// AS itself
//
void D3D12HelloTriangle::CreateTopLevelAS(
    const std::vector<std::pair<ComPtr<ID3D12Resource>, DirectX::XMMATRIX>>
        &instances, // pair of bottom level AS and matrix of the instance
    // #DXR Extra - Refitting
    bool updateOnly // If true the top-level AS will only be refitted and not
                    // rebuilt from scratch
) {

  // #DXR Extra - Refitting
  if (!updateOnly) {
    // Gather all the instances into the builder helper
    for (size_t i = 0; i < instances.size(); i++) {
      m_topLevelASGenerator.AddInstance(
          instances[i].first.Get(), instances[i].second, static_cast<UINT>(i),
          static_cast<UINT>(2 * i));
    }

    // As for the bottom-level AS, the building the AS requires some scratch
    // space to store temporary data in addition to the actual AS. In the case
    // of the top-level AS, the instance descriptors also need to be stored in
    // GPU memory. This call outputs the memory requirements for each (scratch,
    // results, instance descriptors) so that the application can allocate the
    // corresponding memory
    UINT64 scratchSize, resultSize, instanceDescsSize;

    m_topLevelASGenerator.ComputeASBufferSizes(
        m_device.Get(), false /* static scene: no refit, fastest traversal */, &scratchSize, &resultSize, &instanceDescsSize);

    // Create the scratch and result buffers. Since the build is all done on
    // GPU, those can be allocated on the default heap
    m_topLevelASBuffers.pScratch = nv_helpers_dx12::CreateBuffer(
        m_device.Get(), scratchSize, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS,
        D3D12_RESOURCE_STATE_COMMON,
        nv_helpers_dx12::kDefaultHeapProps);
    m_topLevelASBuffers.pResult = nv_helpers_dx12::CreateBuffer(
        m_device.Get(), resultSize, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS,
        D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE,
        nv_helpers_dx12::kDefaultHeapProps);

    // The buffer describing the instances: ID, shader binding information,
    // matrices ... Those will be copied into the buffer by the helper through
    // mapping, so the buffer has to be allocated on the upload heap.
    m_topLevelASBuffers.pInstanceDesc = nv_helpers_dx12::CreateBuffer(
        m_device.Get(), instanceDescsSize, D3D12_RESOURCE_FLAG_NONE,
        D3D12_RESOURCE_STATE_GENERIC_READ, nv_helpers_dx12::kUploadHeapProps);
  }
  // After all the buffers are allocated, or if only an update is required, we
  // can build the acceleration structure. Note that in the case of the update
  // we also pass the existing AS as the 'previous' AS, so that it can be
  // refitted in place.
  m_topLevelASGenerator.Generate(m_commandList.Get(),
                                 m_topLevelASBuffers.pScratch.Get(),
                                 m_topLevelASBuffers.pResult.Get(),
                                 m_topLevelASBuffers.pInstanceDesc.Get(),
                                 updateOnly, m_topLevelASBuffers.pResult.Get());
}

// Random Material Generation Function
Material D3D12HelloTriangle::CreateRandomMaterial() {
	Material mat;
	float matteValue = static_cast<float>(rand()) / static_cast<float>(RAND_MAX);

	// Randomize material properties
	mat.attenuation = XMVECTOR{
		static_cast<float>(rand()) / static_cast<float>(RAND_MAX), // Red
		static_cast<float>(rand()) / static_cast<float>(RAND_MAX), // Green
		static_cast<float>(rand()) / static_cast<float>(RAND_MAX), // Blue
		1.0f // Alpha
	};
	mat.refractionIndex = matteValue < 0.95 ? 0.0f : static_cast<float>(rand()) / static_cast<float>(RAND_MAX) * 0.9 + 1.0f; // Refractive index for dielectric materials 
	mat.fuzz = matteValue < 0.95 ? matteValue * 0.1f : 0.0f; // Fuzz for metallic materials
	mat.matte = matteValue;

	return mat;
}

// Sphere Addition Function
void D3D12HelloTriangle::AddRandomSpheres(int numSpheres, float minSphereRadius, float maxSphereRadius) {
	int gridSize = ceil(sqrt(numSpheres)); 
	float spacing = maxSphereRadius * 5.0f; 
	float jitter = spacing * 0.5f; // Maximum random displacement from the grid position

	for (int i = 0; i < numSpheres; ++i) {
		int gridX = i % gridSize;
		int gridZ = i / gridSize;

		float baseX = gridX * spacing + 2.0f;
		float baseZ = gridZ * spacing + 2.0f;

		// Apply a random jitter within the bounds of the grid cell
		float offsetX = (static_cast<float>(rand()) / static_cast<float>(RAND_MAX) - 0.5f) * jitter;
		float offsetZ = (static_cast<float>(rand()) / static_cast<float>(RAND_MAX) - 0.5f) * jitter;

		// Random center position
		XMVECTOR center = XMVectorSet(
			baseX + offsetX, 
			0.42, 
			baseZ + offsetZ, 
			0.0f
		);

		Material sphereMat = CreateRandomMaterial();

		float randomScale = (static_cast<float>(rand()) / static_cast<float>(RAND_MAX));
		float radius = minSphereRadius + randomScale * (maxSphereRadius - minSphereRadius);


		// Determine the hit group based on the matte property
		LPCWSTR hitGroupName;
		if (sphereMat.matte < 0.8f) {
			hitGroupName = L"SphereHitGroupLambertian";
			radius -= 0.1f;
		}
		else if (sphereMat.matte < 0.95f) {
			hitGroupName = L"SphereHitGroupMetal";
		}
		else {
			hitGroupName = L"SphereHitGroupDielectric";
			radius += 0.1f;
		}

		// Add sphere instance
		m_sphere->addSphereInstance(XMMatrixTranslation(XMVectorGetX(center), radius+0.011, XMVectorGetZ(center)), sphereMat, hitGroupName, L"ShadowSphereHitGroup", radius);
		m_instances.push_back({ m_sphere->asBuffers.pResult, m_sphere->getInstance(i).transform });
	}
	float bigMaterialOffset = (gridSize * spacing) / 2.0f;

	Material bigGlassMaterial = CreateRandomMaterial();
	bigGlassMaterial.refractionIndex = 1.5;

	m_sphere->addSphereInstance(XMMatrixTranslation(0.0f + bigMaterialOffset, 1.011f, 0.0f + bigMaterialOffset) , bigGlassMaterial , L"SphereHitGroupDielectric", L"ShadowSphereHitGroup", 1.0f);
	m_instances.push_back({ m_sphere->asBuffers.pResult, m_sphere->getInstance(numSpheres ).transform });

	Material bigLambertianMaterial = CreateRandomMaterial();
	bigLambertianMaterial.attenuation = XMVECTOR{ 0.4, 0.2, 0.1, 1.0f};

	m_sphere->addSphereInstance(XMMatrixTranslation((-4.0f + bigMaterialOffset), 1.011f, (0 + bigMaterialOffset)), bigLambertianMaterial, L"SphereHitGroupLambertian", L"ShadowSphereHitGroup", 1.0f);
	m_instances.push_back({ m_sphere->asBuffers.pResult, m_sphere->getInstance(numSpheres + 1).transform });

	Material bigMetalMaterial = CreateRandomMaterial();
	bigMetalMaterial.attenuation = XMVECTOR{ 0.7, 0.6, 0.5, 1.0f };
	bigMetalMaterial.fuzz = 0.0f;

	m_sphere->addSphereInstance(XMMatrixTranslation((4.0f + bigMaterialOffset), 1.011f, (0 + bigMaterialOffset)), bigMetalMaterial, L"SphereHitGroupMetal", L"ShadowSphereHitGroup", 1.0f);
	m_instances.push_back({ m_sphere->asBuffers.pResult, m_sphere->getInstance(numSpheres + 2).transform });
}

// Add Ground Function
void D3D12HelloTriangle::AddGround(Material groundMaterial) {
	// Add plane instance with identity matrix, meaning no transformation.
	m_planeMesh->addInstance(XMMatrixIdentity(), groundMaterial, L"HitGroup", L"ShadowHitGroup");
	m_instances.push_back({ m_planeMesh->asBuffers.pResult, m_planeMesh->getInstance(0).transform });
}

// Main Function or Initialization Function
void D3D12HelloTriangle::CreateScene(int numSpheres, float minSphereRadius, float maxSphereRadius) {
	// Initialize random seed
	field.seed=IsBenchMode() || wcsstr(GetCommandLineW(),L"--kerr2") ? 1234u : unsigned(time(nullptr));
    wchar_t seedText[32]={};
    if(GetEnvironmentVariableW(L"MAMAS_SEED",seedText,32)) field.seed=wcstoul(seedText,nullptr,10);
    srand(field.seed);

	// Define ground material and add ground
	Material groundMaterial;
	groundMaterial.attenuation = XMVECTOR{ 0.8f, 0.8f, 0.8f, 1.0f };
	groundMaterial.refractionIndex = 0.0f;
	groundMaterial.fuzz = 0.0f;
	groundMaterial.matte = 1.0f; // Non-reflective surface

	// Add random spheres
	AddRandomSpheres(numSpheres, minSphereRadius, maxSphereRadius);
	AddGround(groundMaterial);

}

//-----------------------------------------------------------------------------
//
// Combine the BLAS and TLAS builds to construct the entire acceleration
// structure required to raytrace the scene
//
void D3D12HelloTriangle::CreateAccelerationStructures() {


  // #DXR Extra: Indexed Geometry
  // Build the bottom AS from the Menger Sponge vertex buffer
  // #DXR Extra: Indexed Geometry
  // Build the bottom AS from the Menger Sponge vertex buffer
  AccelerationStructureBuffers mengerBottomLevelBuffers =
      CreateBottomLevelAS({{m_mengerVB.Get(), m_mengerVertexCount}},
                          {{m_mengerIB.Get(), m_mengerIndexCount}});

  AccelerationStructureBuffers sphereBottomLevelBuffers =
	  CreateBottomLevelAS({ {m_sphereMesh->vertexBuffer.Get(), m_sphereMesh->vertexCount} },
		  { {m_sphereMesh->indexBuffer.Get(), m_sphereMesh->indexCount} });

  // #DXR Extra: Per-Instance Data
  AccelerationStructureBuffers planeBottomLevelBuffers =
      CreateBottomLevelAS({{m_planeBuffer.Get(), 6}});
  BaseObjectClass::totalInstanceCount = 0;


  int numSpheres = 1000;
  float maxSphereRadius = 0.6f;
  float minSphereRadius = 0.2f;
  float extraSpace = 5.0f;

  //ProceduralGeometry proceduralSphere(-0.0f, -0.0f, -0.0f, 1.0f, 1.0f, 1.0f, m_device);
  m_sphere = new Sphere( 1.0f, m_device);
  m_planeMesh = new Plane(XMFLOAT3(-extraSpace, 0.f, -extraSpace), XMFLOAT3(5 * ceil(sqrt(numSpheres)) * maxSphereRadius + extraSpace, 0.f,5 * ceil(sqrt(numSpheres)) * maxSphereRadius+ extraSpace), m_device);
  m_groundMin = XMFLOAT2(-extraSpace, -extraSpace);
  m_groundMax = XMFLOAT2(5 * ceil(sqrt(numSpheres)) * maxSphereRadius + extraSpace,
                         5 * ceil(sqrt(numSpheres)) * maxSphereRadius + extraSpace);


  BLASBuilder blasBuilder(m_device);
  //blasBuilder.AddGeometry(m_sphereMesh);
  blasBuilder.AddGeometry(m_sphere);
  blasBuilder.AddGeometry(m_planeMesh);
  std::vector<ComPtr<ID3D12Resource>> resultBuffers = blasBuilder.BuildBLAS(m_commandList);

  std::mt19937 gen(rd());
  std::uniform_real_distribution<float> distribution(0.0, 1.0); // Adjust range as needed


  std::vector<Material> materials;

  UINT sphere_instances = 2;

  // Define materials with a varied and visually appealing palette

  //XMVECTOR attenuation;
  //float refractionIndex;
  //float fuzz;				// metalness
  //float matte;			// how matte 
  //float padding;

  CreateScene(numSpheres, minSphereRadius, maxSphereRadius);

  m_instances.push_back({ sphereBottomLevelBuffers.pResult,  XMMatrixTranslation(0.6f, 0.01f, 0) });


  CreateTopLevelAS(m_instances);

  // Flush the command list and wait for it to finish
  m_commandList->Close();
  ID3D12CommandList *ppCommandLists[] = {m_commandList.Get()};
  m_commandQueue->ExecuteCommandLists(1, ppCommandLists);
  // Use the same signal-then-increment convention as the render loop. The old
  // increment-then-signal left m_fenceValue pointing at an already completed
  // value, so the first frame did not wait and its allocator was reset while
  // the GPU was still using it (D3D12 ERROR #552 COMMAND_ALLOCATOR_SYNC).
  WaitForPreviousFrame();

  // Once the command list is finished executing, reset it to be reused for
  // rendering
  ThrowIfFailed(
      m_commandList->Reset(m_commandAllocator.Get(), m_pipelineState.Get()));


}

//-----------------------------------------------------------------------------
// The ray generation shader needs to access 2 resources: the raytracing output
// and the top-level acceleration structure
//

ComPtr<ID3D12RootSignature> D3D12HelloTriangle::CreateRayGenSignature() {
  nv_helpers_dx12::RootSignatureGenerator rsc;
  rsc.AddRootParameter(D3D12_ROOT_PARAMETER_TYPE_CBV, 1 /*b1*/); // frame index

  rsc.AddHeapRangesParameter(
      {{0 /*u0*/, 1 /*1 descriptor */, 0 /*use the implicit register space 0*/,
        D3D12_DESCRIPTOR_RANGE_TYPE_UAV /* UAV representing the output buffer*/,
        0 /*heap slot where the UAV is defined*/},
       {0 /*t0*/, 1, 0,
        D3D12_DESCRIPTOR_RANGE_TYPE_SRV /*Top-level acceleration structure*/,
        1},
       {0 /*b0*/, 1, 0, D3D12_DESCRIPTOR_RANGE_TYPE_CBV /*Camera parameters*/,
        2},
	  {1 /*u0*/, 1 /*1 descriptor */, 0 /*use the implicit register space 0*/,
		D3D12_DESCRIPTOR_RANGE_TYPE_UAV /* UAV representing the output buffer*/,
		5 /*heap slot where the UAV is defined*/} });

  return rsc.Generate(m_device.Get(), true);
}

//-----------------------------------------------------------------------------
// The hit shader communicates only through the ray payload, and therefore does
// not require any resources
//
ComPtr<ID3D12RootSignature> D3D12HelloTriangle::CreateHitSignature() {
  nv_helpers_dx12::RootSignatureGenerator rsc;
  rsc.AddRootParameter(D3D12_ROOT_PARAMETER_TYPE_SRV,
                       0 /*t0*/); // vertices and colors
  rsc.AddRootParameter(D3D12_ROOT_PARAMETER_TYPE_SRV, 1 /*t1*/); // indices
  // #DXR Extra: Per-Instance Data
  // The vertex colors may differ for each instance, so it is not possible to
  // point to a single buffer in the heap. Instead we use the concept of root
  // parameters, which are defined directly by a pointer in memory. In the
  // shader binding table we will associate each hit shader instance with its
  // constant buffer. Here we bind the buffer to the first slot, accessible in
  // HLSL as register(b0)
  rsc.AddRootParameter(D3D12_ROOT_PARAMETER_TYPE_CBV, 0);

  // Additional binding for the camera buffer, using a different register, like b1
  rsc.AddRootParameter(D3D12_ROOT_PARAMETER_TYPE_CBV, 1 /*b1*/); // camera parameters
  

  // #DXR Extra - Another ray type
  // Add a single range pointing to the TLAS in the heap
  rsc.AddHeapRangesParameter({
      {2 /*t2*/, 1, 0, D3D12_DESCRIPTOR_RANGE_TYPE_SRV,
       1 /*2nd slot of the heap*/},
	   {1 /*b1*/, 1, 1, D3D12_DESCRIPTOR_RANGE_TYPE_CBV /*scene parameters*/,
		3},
		{3 /*t4*/, 1, 0, D3D12_DESCRIPTOR_RANGE_TYPE_SRV /*material*/,
		4}
  });
  return rsc.Generate(m_device.Get(), true);
}

ComPtr<ID3D12RootSignature> D3D12HelloTriangle::CreateSphereHitGroupSignature() {
  nv_helpers_dx12::RootSignatureGenerator rsc;

  //rsc.AddRootParameter(D3D12_ROOT_PARAMETER_TYPE_SRV,
	 // 0 /*t0*/); // spheres

  // Additional binding for the camera buffer, using a different register, like b1
  rsc.AddRootParameter(D3D12_ROOT_PARAMETER_TYPE_CBV, 0 /*b0*/); // transformation

  // #DXR Extra - Another ray type
  // Add a single range pointing to the TLAS in the heap
  rsc.AddHeapRangesParameter({
	  {0 /*t0*/, 1, 1, D3D12_DESCRIPTOR_RANGE_TYPE_SRV,
	   1 /*2nd slot of the heap*/},
	   {0 /*b0*/, 1, 1, D3D12_DESCRIPTOR_RANGE_TYPE_CBV /*Camera parameters*/,
		2} ,
	   {1 /*b1*/, 1, 1, D3D12_DESCRIPTOR_RANGE_TYPE_CBV /*scene parameters*/,
		3},
		{0 /*t0*/, 1, 0, D3D12_DESCRIPTOR_RANGE_TYPE_SRV /*material*/,
		4}
  });
  return rsc.Generate(m_device.Get(), true);
}

//-----------------------------------------------------------------------------
// The miss shader communicates only through the ray payload, and therefore
// does not require any resources
//
ComPtr<ID3D12RootSignature> D3D12HelloTriangle::CreateMissSignature() {
  nv_helpers_dx12::RootSignatureGenerator rsc;
  return rsc.Generate(m_device.Get(), true);
}

//-----------------------------------------------------------------------------
//
// The raytracing pipeline binds the shader code, root signatures and pipeline
// characteristics in a single structure used by DXR to invoke the shaders and
// manage temporary memory during raytracing
//
//
void D3D12HelloTriangle::CreateRaytracingPipeline() {
  nv_helpers_dx12::RayTracingPipelineGenerator pipeline(m_device.Get());

  // The pipeline contains the DXIL code of all the shaders potentially executed
  // during the raytracing process. This section compiles the HLSL code into a
  // set of DXIL libraries. We chose to separate the code in several libraries
  // by semantic (ray generation, hit, miss) for clarity. Any code layout can be
  // used.
  m_rayGenLibrary = nv_helpers_dx12::CompileShaderLibrary(L"RayGen.hlsl");
  m_missLibrary = nv_helpers_dx12::CompileShaderLibrary(L"Miss.hlsl");
  m_hitLibrary = nv_helpers_dx12::CompileShaderLibrary(L"Hit.hlsl");

  m_sphereHitLibrary = nv_helpers_dx12::CompileShaderLibrary(L"SphereHit.hlsl");
  m_sphereIntersectionLibrary = nv_helpers_dx12::CompileShaderLibrary(L"Intersection.hlsl");

  m_sphereShadowHitLibrary = nv_helpers_dx12::CompileShaderLibrary(L"ShadowRaySphere.hlsl");
  pipeline.AddLibrary(m_sphereShadowHitLibrary.Get(),
	  { L"ShadowSphereClosestHit", L"ShadowSphereMiss" });
  m_shadowSphereSignature = CreateSphereHitGroupSignature();

  // #DXR Extra - Another ray type
  m_shadowLibrary = nv_helpers_dx12::CompileShaderLibrary(L"ShadowRay.hlsl");
  pipeline.AddLibrary(m_shadowLibrary.Get(),
                      {L"ShadowClosestHit", L"ShadowMiss"});
  m_shadowSignature = CreateHitSignature();

  // In a way similar to DLLs, each library is associated with a number of
  // exported symbols. This
  // has to be done explicitly in the lines below. Note that a single library
  // can contain an arbitrary number of symbols, whose semantic is given in HLSL
  // using the [shader("xxx")] syntax
  pipeline.AddLibrary(m_rayGenLibrary.Get(), {L"RayGen"});
  pipeline.AddLibrary(m_missLibrary.Get(), {L"Miss"});
  // #DXR Extra: Per-Instance Data
  pipeline.AddLibrary(m_hitLibrary.Get(), {L"ClosestHit", L"PlaneClosestHit"});

  pipeline.AddLibrary(m_sphereHitLibrary.Get(), { L"SphereClosestHitLambertian", L"SphereClosestHitMetal", L"SphereClosestHitDielectric" });
  pipeline.AddLibrary(m_sphereIntersectionLibrary.Get(), { L"SphereIntersection"});

  // To be used, each DX12 shader needs a root signature defining which
  // parameters and buffers will be accessed.
  m_rayGenSignature = CreateRayGenSignature();
  m_missSignature = CreateMissSignature();
  m_hitSignature = CreateHitSignature();
  m_sphereHitGroupSignature = CreateSphereHitGroupSignature();

  // 3 different shaders can be invoked to obtain an intersection: an
  // intersection shader is called
  // when hitting the bounding box of non-triangular geometry. This is beyond
  // the scope of this tutorial. An any-hit shader is called on potential
  // intersections. This shader can, for example, perform alpha-testing and
  // discard some intersections. Finally, the closest-hit program is invoked on
  // the intersection point closest to the ray origin. Those 3 shaders are bound
  // together into a hit group.

  // Note that for triangular geometry the intersection shader is built-in. An
  // empty any-hit shader is also defined by default, so in our simple case each
  // hit group contains only the closest hit shader. Note that since the
  // exported symbols are defined above the shaders can be simply referred to by
  // name.

  // Hit group for the triangles, with a shader simply interpolating vertex
  // colors
  pipeline.AddHitGroup(L"HitGroup", L"ClosestHit");
  // #DXR Extra: Per-Instance Data
  pipeline.AddHitGroup(L"PlaneHitGroup", L"PlaneClosestHit");
  // #DXR Extra - Another ray type
  // Hit group for all geometry when hit by a shadow ray
  pipeline.AddHitGroup(L"ShadowHitGroup", L"ShadowClosestHit");

  pipeline.AddHitGroup(L"ShadowSphereHitGroup", L"ShadowSphereClosestHit", L"", L"SphereIntersection", D3D12_HIT_GROUP_TYPE_PROCEDURAL_PRIMITIVE);

  pipeline.AddHitGroup(L"SphereHitGroupLambertian",  L"SphereClosestHitLambertian",  L"", L"SphereIntersection", D3D12_HIT_GROUP_TYPE_PROCEDURAL_PRIMITIVE);
  pipeline.AddHitGroup(L"SphereHitGroupMetal",  L"SphereClosestHitMetal",  L"", L"SphereIntersection", D3D12_HIT_GROUP_TYPE_PROCEDURAL_PRIMITIVE);
  pipeline.AddHitGroup(L"SphereHitGroupDielectric",  L"SphereClosestHitDielectric",  L"", L"SphereIntersection", D3D12_HIT_GROUP_TYPE_PROCEDURAL_PRIMITIVE);

  // The following section associates the root signature to each shader. Note
  // that we can explicitly show that some shaders share the same root signature
  // (eg. Miss and ShadowMiss). Note that the hit shaders are now only referred
  // to as hit groups, meaning that the underlying intersection, any-hit and
  // closest-hit shaders share the same root signature.
  pipeline.AddRootSignatureAssociation(m_rayGenSignature.Get(), {L"RayGen"});
  pipeline.AddRootSignatureAssociation(m_missSignature.Get(), {L"Miss"});
  pipeline.AddRootSignatureAssociation(m_hitSignature.Get(), { L"HitGroup" });

  // #DXR Extra - Another ray type
  pipeline.AddRootSignatureAssociation(m_shadowSignature.Get(),
                                       {L"ShadowHitGroup"});

  pipeline.AddRootSignatureAssociation(m_shadowSphereSignature.Get(),
	  { L"ShadowSphereHitGroup" });

  pipeline.AddRootSignatureAssociation(m_sphereHitGroupSignature.Get(), { L"SphereHitGroupLambertian" });
  pipeline.AddRootSignatureAssociation(m_sphereHitGroupSignature.Get(), { L"SphereHitGroupMetal" });
  pipeline.AddRootSignatureAssociation(m_sphereHitGroupSignature.Get(), { L"SphereHitGroupDielectric" });

  // #DXR Extra - Another ray type
  pipeline.AddRootSignatureAssociation(m_missSignature.Get(),
                                       {L"Miss", L"ShadowMiss", L"ShadowSphereMiss"});

  // #DXR Extra: Per-Instance Data
  pipeline.AddRootSignatureAssociation(m_hitSignature.Get(),
                                       {L"HitGroup", L"PlaneHitGroup"});
  // The payload size defines the maximum size of the data carried by the rays,
  // ie. the the data
  // exchanged between shaders, such as the HitInfo structure in the HLSL code.
  // It is important to keep this value as low as possible as a too high value
  // would result in unnecessary memory consumption and cache trashing.
  pipeline.SetMaxPayloadSize(11 * sizeof(float)); // HitInfo: color, hitT, nextOrigin, seed, nextDir (44 bytes)

  // Upon hitting a surface, DXR can provide several attributes to the hit. In
  // our sample we just use the barycentric coordinates defined by the weights
  // u,v of the last two vertices of the triangle. The actual barycentrics can
  // be obtained using float3 barycentrics = float3(1.f-u-v, u, v);
  pipeline.SetMaxAttributeSize(3 * sizeof(float)); // SphereAttributes: normal (triangles use 2 floats)

  // The raytracing process can shoot rays from existing hit points, resulting
  // in nested TraceRay calls. Our sample code traces only primary rays, which
  // then requires a trace depth of 1. Note that this recursion depth should be
  // kept to a minimum for best performance. Path tracing algorithms can be
  // easily flattened into a simple loop in the ray generation.
  pipeline.SetMaxRecursionDepth(1); // paths are traced iteratively in RayGen, hit shaders never call TraceRay

  // Compile the pipeline for execution on the GPU
  m_rtStateObject = pipeline.Generate();

  // Cast the state object into a properties object, allowing to later access
  // the shader pointers by name
  ThrowIfFailed(
      m_rtStateObject->QueryInterface(IID_PPV_ARGS(&m_rtStateObjectProps)));
}

//-----------------------------------------------------------------------------
//
// Allocate the buffer holding the raytracing output, with the same size as the
// output image
//
void D3D12HelloTriangle::CreateRaytracingOutputBuffer() {
  D3D12_RESOURCE_DESC resDesc = {};
  resDesc.DepthOrArraySize = 1;
  resDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
  // The backbuffer is actually DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, but sRGB
  // formats cannot be used with UAVs. For accuracy we should convert to sRGB
  // ourselves in the shader
  resDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;

  resDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
  resDesc.Width = GetWidth();
  resDesc.Height = GetHeight();
  resDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
  resDesc.MipLevels = 1;
  resDesc.SampleDesc.Count = 1;
  ThrowIfFailed(m_device->CreateCommittedResource(
      &nv_helpers_dx12::kDefaultHeapProps, D3D12_HEAP_FLAG_NONE, &resDesc,
      D3D12_RESOURCE_STATE_COPY_SOURCE, nullptr,
      IID_PPV_ARGS(&m_outputResource)));
}

//-----------------------------------------------------------------------------
//
// Allocate the buffer holding the raytracing output, with the same size as the
// output image
//
void D3D12HelloTriangle::CreateRaytracingAccumulatedOutputBuffer() {
	D3D12_RESOURCE_DESC resDesc = {};
	resDesc.DepthOrArraySize = 1;
	resDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;

	// Use a high-precision floating-point format for HDR
	resDesc.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;

	resDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
	resDesc.Width = GetWidth();
	resDesc.Height = GetHeight();
	resDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
	resDesc.MipLevels = 1;
	resDesc.SampleDesc.Count = 1;

	// Create the resource. It is only ever accessed as a UAV by the RayGen
	// shader (read + write), never copied, so it lives in UNORDERED_ACCESS for
	// its whole lifetime and needs no transitions. Consecutive frames are
	// already serialized by WaitForPreviousFrame().
	ThrowIfFailed(m_device->CreateCommittedResource(
		&nv_helpers_dx12::kDefaultHeapProps, D3D12_HEAP_FLAG_NONE, &resDesc,
		D3D12_RESOURCE_STATE_UNORDERED_ACCESS, nullptr,
		IID_PPV_ARGS(&m_accumulatedOutputResource)));
}


//-----------------------------------------------------------------------------
//
// Create the main heap used by the shaders, which will give access to the
// raytracing output and the top-level acceleration structure
//
void D3D12HelloTriangle::CreateShaderResourceHeap() {
	// Create a SRV/UAV/CBV descriptor heap.
	// We now need 4 entries - 1 SRV for the TLAS, 1 UAV for the raytracing output, 
	// 1 CBV for the camera matrices, and 1 CBV for the SceneConstantBuffer
	m_srvUavHeap = nv_helpers_dx12::CreateDescriptorHeap(
		m_device.Get(), 6, D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, true);


  // Get a handle to the heap memory on the CPU side, to be able to write the
  // descriptors directly
  D3D12_CPU_DESCRIPTOR_HANDLE srvHandle =
      m_srvUavHeap->GetCPUDescriptorHandleForHeapStart();

  // Create the UAV. Based on the root signature we created it is the first
  // entry. The Create*View methods write the view information directly into
  // srvHandle
  D3D12_UNORDERED_ACCESS_VIEW_DESC uavDesc = {};
  uavDesc.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
  m_device->CreateUnorderedAccessView(m_outputResource.Get(), nullptr, &uavDesc,
                                      srvHandle);

  // Add the Top Level AS SRV right after the raytracing output buffer
  srvHandle.ptr += m_device->GetDescriptorHandleIncrementSize(
      D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

  D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc;
  srvDesc.Format = DXGI_FORMAT_UNKNOWN;
  srvDesc.ViewDimension = D3D12_SRV_DIMENSION_RAYTRACING_ACCELERATION_STRUCTURE;
  srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
  srvDesc.RaytracingAccelerationStructure.Location =
      m_topLevelASBuffers.pResult->GetGPUVirtualAddress();
  // Write the acceleration structure view in the heap
  m_device->CreateShaderResourceView(nullptr, &srvDesc, srvHandle);

  // #DXR Extra: Perspective Camera
  // Add the constant buffer for the camera after the TLAS
  srvHandle.ptr += m_device->GetDescriptorHandleIncrementSize(
      D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

  // Describe and create a constant buffer view for the camera
  D3D12_CONSTANT_BUFFER_VIEW_DESC cbvDesc = {};
  cbvDesc.BufferLocation = m_cameraBuffer->GetGPUVirtualAddress();
  cbvDesc.SizeInBytes = m_cameraBufferSize;
  m_device->CreateConstantBufferView(&cbvDesc, srvHandle);

  // Update the srvHandle to point to the next slot in the descriptor heap
  srvHandle.ptr += m_device->GetDescriptorHandleIncrementSize(
	  D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

  // Describe and create a constant buffer view for the SceneConstantBuffer
  D3D12_CONSTANT_BUFFER_VIEW_DESC sceneCbvDesc = {};
  sceneCbvDesc.BufferLocation = m_SceneConstantBuffer->GetGPUVirtualAddress();
  sceneCbvDesc.SizeInBytes = m_SceneConstantBufferSize; // Size must be 256-byte aligned.
  m_device->CreateConstantBufferView(&sceneCbvDesc, srvHandle);


  srvHandle.ptr += m_device->GetDescriptorHandleIncrementSize(
	  D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

  D3D12_SHADER_RESOURCE_VIEW_DESC srvDescMaterial = {};
  srvDescMaterial.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
  srvDescMaterial.Format = DXGI_FORMAT_UNKNOWN;
  srvDescMaterial.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
  srvDescMaterial.Buffer.NumElements = BaseObjectClass::totalInstanceCount;
  srvDescMaterial.Buffer.StructureByteStride = sizeof(Material);
  srvDescMaterial.Buffer.Flags = D3D12_BUFFER_SRV_FLAG_NONE;
  m_device->CreateShaderResourceView(BaseObjectClass::m_materialBuffer.Get(), &srvDescMaterial, srvHandle); //CHANGE!!!!!!!!!!!!!!!!!

  srvHandle.ptr += m_device->GetDescriptorHandleIncrementSize(
	  D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

  D3D12_UNORDERED_ACCESS_VIEW_DESC uavAccDesc = {};
  uavAccDesc.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
  m_device->CreateUnorderedAccessView(m_accumulatedOutputResource.Get(), nullptr, &uavAccDesc,
	  srvHandle);
}

//-----------------------------------------------------------------------------
//
// The Shader Binding Table (SBT) is the cornerstone of the raytracing setup:
// this is where the shader resources are bound to the shaders, in a way that
// can be interpreted by the raytracer on GPU. In terms of layout, the SBT
// contains a series of shader IDs with their resource pointers. The SBT
// contains the ray generation shader, the miss shaders, then the hit groups.
// Using the helper class, those can be specified in arbitrary order.
//
void D3D12HelloTriangle::CreateShaderBindingTable() {
  // The SBT helper class collects calls to Add*Program.  If called several
  // times, the helper must be emptied before re-adding shaders.
  m_sbtHelper.Reset();

  // The pointer to the beginning of the heap is the only parameter required by
  // shaders without root parameters
  D3D12_GPU_DESCRIPTOR_HANDLE srvUavHeapHandle =
      m_srvUavHeap->GetGPUDescriptorHandleForHeapStart();

  // The helper treats both root parameter pointers and heap pointers as void*,
  // while DX12 uses the
  // D3D12_GPU_DESCRIPTOR_HANDLE to define heap pointers. The pointer in this
  // struct is a UINT64, which then has to be reinterpreted as a pointer.
  auto heapPointer = reinterpret_cast<UINT64 *>(srvUavHeapHandle.ptr);

  // The ray generation only uses heap data
  m_sbtHelper.AddRayGenerationProgram(L"RayGen", { (void*)(m_frameIndexConstantBuffer->GetGPUVirtualAddress()), heapPointer});

  // The miss and hit shaders do not access any external resources: instead they
  // communicate their results through the ray payload
  m_sbtHelper.AddMissProgram(L"Miss", {});
  // #DXR Extra - Another ray type
  m_sbtHelper.AddMissProgram(L"ShadowMiss", {});

  // #DXR Extra: Per-Instance Data
  // We have 3 triangles, each of which needs to access its own constant buffer
  // as a root parameter in its primary hit shader. The shadow hit only sets a
  // boolean m_visibility in the payload, and does not require external data
  //for (int i = 0; i < 3; ++i)


  //{
	 // m_sbtHelper.AddHitGroup(
		//  L"HitGroup",
		//  { (void*)(m_sphereMesh->vertexBuffer->GetGPUVirtualAddress()),
		//   (void*)(m_sphereMesh->indexBuffer->GetGPUVirtualAddress()),
		//   (void*)(m_perInstanceConstantBuffers[0]->GetGPUVirtualAddress()),
		// (void*)(m_cameraBuffer->GetGPUVirtualAddress()) });
	 // // #DXR Extra - Another ray type
	 // m_sbtHelper.AddHitGroup(L"ShadowHitGroup", {});
  //}
  // Every SBT record must provide ALL root parameters of the local root
  // signature associated with its hit group, in order. Missing entries leave
  // garbage in the record (e.g. an invalid descriptor table for the TLAS),
  // which makes TraceRay from the hit shader hang the GPU (TDR).

  // Sphere hit groups (CreateSphereHitGroupSignature): [b0 CBV transform, heap table]
  for (UINT i = 0; i < m_sphere->getSphereInstanceCount(); ++i)
  {
	  void* transformCB = (void*)(m_sphere->getInstanceBuffer(i)->GetGPUVirtualAddress());
	  m_sbtHelper.AddHitGroup(BaseObjectClass::m_hitGroups[i].first, { transformCB, heapPointer });
	  // #DXR Extra - Another ray type
	  m_sbtHelper.AddHitGroup(BaseObjectClass::m_hitGroups[i].second, { transformCB, heapPointer });
  }

  // Triangle hit groups (CreateHitSignature): [t0 SRV, t1 SRV, b0 CBV, b1 CBV, heap table]
  const std::vector<void*> triangleHitParams = {
	  (void*)(m_sphereMesh->vertexBuffer->GetGPUVirtualAddress()),
	  (void*)(m_sphereMesh->indexBuffer->GetGPUVirtualAddress()),
	  (void*)(m_perInstanceConstantBuffers[0]->GetGPUVirtualAddress()),
	  (void*)(m_cameraBuffer->GetGPUVirtualAddress()),
	  heapPointer };

  for (UINT i = 0; i < m_planeMesh->getPlaneInstanceCount(); ++i)
  {
	  m_sbtHelper.AddHitGroup(L"PlaneHitGroup", triangleHitParams);
	  // #DXR Extra - Another ray type
	  m_sbtHelper.AddHitGroup(L"ShadowHitGroup", triangleHitParams);
  }

  {
	  m_sbtHelper.AddHitGroup(L"HitGroup", triangleHitParams);
	  // #DXR Extra - Another ray type
	  m_sbtHelper.AddHitGroup(L"ShadowHitGroup", triangleHitParams);
  }






  // Compute the size of the SBT given the number of shaders and their
  // parameters
  uint32_t sbtSize = m_sbtHelper.ComputeSBTSize();

  // Create the SBT on the upload heap. This is required as the helper will use
  // mapping to write the SBT contents. After the SBT compilation it could be
  // copied to the default heap for performance.
  m_sbtStorage = nv_helpers_dx12::CreateBuffer(
      m_device.Get(), sbtSize, D3D12_RESOURCE_FLAG_NONE,
      D3D12_RESOURCE_STATE_GENERIC_READ, nv_helpers_dx12::kUploadHeapProps);
  if (!m_sbtStorage) {
    throw std::logic_error("Could not allocate the shader binding table");
  }
  // Compile the SBT from the shader and parameters info
  m_sbtHelper.Generate(m_sbtStorage.Get(), m_rtStateObjectProps.Get());
}

//----------------------------------------------------------------------------------
//
// The camera buffer is a constant buffer that stores the transform matrices of
// the camera, for use by both the rasterization and raytracing. This method
// allocates the buffer where the matrices will be copied. For the sake of code
// clarity, it also creates a heap containing only this buffer, to use in the
// rasterization path.
//
// #DXR Extra: Perspective Camera
void D3D12HelloTriangle::CreateCameraBuffer() {
  uint32_t nbMatrix = 4; // view, perspective, viewInv, perspectiveInv
  m_cameraBufferSize = nbMatrix * sizeof(XMMATRIX);

  // Create the constant buffer for all matrices
  m_cameraBuffer = nv_helpers_dx12::CreateBuffer(
      m_device.Get(), m_cameraBufferSize, D3D12_RESOURCE_FLAG_NONE,
      D3D12_RESOURCE_STATE_GENERIC_READ, nv_helpers_dx12::kUploadHeapProps);

  // #DXR Extra - Refitting
  // Create a descriptor heap that will be used by the rasterization shaders:
  // Camera matrices and per-instance matrices
  m_constHeap = nv_helpers_dx12::CreateDescriptorHeap(
      m_device.Get(), 2, D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, true);

  // Describe and create the constant buffer view.
  D3D12_CONSTANT_BUFFER_VIEW_DESC cbvDesc = {};
  cbvDesc.BufferLocation = m_cameraBuffer->GetGPUVirtualAddress();
  cbvDesc.SizeInBytes = m_cameraBufferSize;

  // Get a handle to the heap memory on the CPU side, to be able to write the
  // descriptors directly
  D3D12_CPU_DESCRIPTOR_HANDLE srvHandle =
      m_constHeap->GetCPUDescriptorHandleForHeapStart();
  m_device->CreateConstantBufferView(&cbvDesc, srvHandle);

  // #DXR Extra - Refitting
  // Add the per-instance buffer
  srvHandle.ptr += m_device->GetDescriptorHandleIncrementSize(
      D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

  // Material Stuctured Buffer
  D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc;
  srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
  srvDesc.Format = DXGI_FORMAT_UNKNOWN;
  srvDesc.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
  srvDesc.Buffer.FirstElement = 0;
  srvDesc.Buffer.NumElements = static_cast<UINT>(m_instances.size());
  srvDesc.Buffer.StructureByteStride = sizeof(InstanceProperties);
  srvDesc.Buffer.Flags = D3D12_BUFFER_SRV_FLAG_NONE;
  // Write the per-instance buffer view in the heap
  m_device->CreateShaderResourceView(m_instanceProperties.Get(), &srvDesc,
                                     srvHandle);
}

// #DXR Extra: Perspective Camera
//--------------------------------------------------------------------------------
// Create and copies the viewmodel and perspective matrices of the camera
//
void D3D12HelloTriangle::UpdateCameraBuffer() {
  std::vector<XMMATRIX> matrices(4);

  // Initialize the view matrix, ideally this should be based on user
  // interactions The lookat and perspective matrices used for rasterization are
  // defined to transform world-space vertices into a [0,1]x[0,1]x[0,1] camera
  // space
  const glm::mat4 &mat = nv_helpers_dx12::CameraManip.getMatrix();
  matrices[0] = m_camera->GetViewMatrix();
  //memcpy(&matrices[0].r->m128_f32[0], glm::value_ptr(mat), 16 * sizeof(float));

  float fovAngleY = 45.0f * XM_PI / 180.0f;
  // Projection from the camera (left-handed like the view matrix; the field
  // of view changes with zoom and sprint)
  (void)fovAngleY;
  matrices[1] = m_camera->GetProjectionMatrix();

  // Raytracing has to do the contrary of rasterization: rays are defined in
  // camera space, and are transformed into world space. To do this, we need to
  // store the inverse matrices as well.
  XMVECTOR det;
  matrices[2] = XMMatrixInverse(&det, matrices[0]);
  matrices[3] = XMMatrixInverse(&det, matrices[1]);

  // Copy the matrix contents
  uint8_t *pData;
	  ThrowIfFailed(m_cameraBuffer->Map(0, nullptr, (void **)&pData));
  memcpy(pData, matrices.data(), m_cameraBufferSize);
  m_cameraBuffer->Unmap(0, nullptr);
}

void D3D12HelloTriangle::CreateSceneConstantBuffer() {
	m_SceneConstantBufferSize = sizeof(SceneConstantBuffer);
	m_SceneConstantBufferSize = (m_SceneConstantBufferSize + 255) & ~255; // Align to 256 bytes

	m_SceneConstantBuffer = nv_helpers_dx12::CreateBuffer(
		m_device.Get(), m_SceneConstantBufferSize, D3D12_RESOURCE_FLAG_NONE,
		D3D12_RESOURCE_STATE_GENERIC_READ, nv_helpers_dx12::kUploadHeapProps);
}

void D3D12HelloTriangle::UpdateSceneConstantBuffer() {
	uint8_t* pData = nullptr;
	ThrowIfFailed(m_SceneConstantBuffer->Map(0, nullptr, reinterpret_cast<void**>(&pData)));

	if (pData) {
		memcpy(pData, &m_scene, sizeof(SceneConstantBuffer)); // Copy actual data size
		m_SceneConstantBuffer->Unmap(0, nullptr);
	}
	else {
		throw std::runtime_error("Unable to map scene constant buffer.");
	}
}

void D3D12HelloTriangle::CreateFrameIndexConstantBuffer() {
	m_frameIndexConstantBufferSize = sizeof(FrameBuffer);
	m_frameIndexConstantBufferSize = (m_frameIndexConstantBufferSize + 255) & ~255; // Align to 256 bytes


	m_frameIndexConstantBuffer = nv_helpers_dx12::CreateBuffer(
		m_device.Get(), m_frameIndexConstantBufferSize, D3D12_RESOURCE_FLAG_NONE,
		D3D12_RESOURCE_STATE_GENERIC_READ, nv_helpers_dx12::kUploadHeapProps);
}

void D3D12HelloTriangle::UpdateFrameIndexConstantBuffer() {
	uint8_t* pData = nullptr;
	ThrowIfFailed(m_frameIndexConstantBuffer->Map(0, nullptr, reinterpret_cast<void**>(&pData)));

	// GPU layout of the RayGen cbuffer 'frameIndex' (b1). HLSL bools are 4 bytes,
	// C++ bools are 1 byte, so the CPU-side FrameBuffer struct must not be
	// copied as-is (its padding bytes would be read as part of cameraMoved).
	struct FrameConstantsGPU {
		float frameIndex;
		UINT  cameraMoved;
		UINT  frameCount; // monotonically increasing, seeds the RNG
		float padding;
	} constants = { m_frameBuffer.frameIndex, m_frameBuffer.cameraMoved ? 1u : 0u, m_time, 0.0f };

	if (pData) {
		memcpy(pData, &constants, sizeof(constants));
		m_frameIndexConstantBuffer->Unmap(0, nullptr);
	}
	else {
		throw std::runtime_error("Unable to map Frame constant buffer.");
	}
}



//--------------------------------------------------------------------------------------------------
//
//
void D3D12HelloTriangle::OnButtonDown(UINT32 lParam) {
  //nv_helpers_dx12::CameraManip.setMousePosition(-GET_X_LPARAM(lParam),
  //                                              -GET_Y_LPARAM(lParam));
  // Mouse buttons are not used. (This used to forward the click coordinates
  // as a key code, which could trigger random movement keys.)
  (void)lParam;
}

//--------------------------------------------------------------------------------------------------
//
//
void D3D12HelloTriangle::OnMouseMove(UINT8 wParam, UINT32 lParam) {
  //using nv_helpers_dx12::Manipulator;
  //Manipulator::Inputs inputs;
  //inputs.lmb = wParam & MK_LBUTTON;
  //inputs.mmb = wParam & MK_MBUTTON;
  //inputs.rmb = wParam & MK_RBUTTON;

  //if (!inputs.lmb && !inputs.rmb && !inputs.mmb)
  //  return; // no mouse button pressed
  m_frameBuffer.cameraMoved = true;
  m_frameBuffer.frameIndex = 0;


  //inputs.ctrl = GetAsyncKeyState(VK_CONTROL);
  //inputs.shift = GetAsyncKeyState(VK_SHIFT);
  //inputs.alt = GetAsyncKeyState(VK_MENU);

  //CameraManip.mouseMove(-GET_X_LPARAM(lParam), -GET_Y_LPARAM(lParam), inputs);
	//m_camera->OnMouseMove(lParam);
}

void D3D12HelloTriangle::OnMouseMove(int deltaX, int deltaY) {
  //using nv_helpers_dx12::Manipulator;
  //Manipulator::Inputs inputs;
  //inputs.lmb = wParam & MK_LBUTTON;
  //inputs.mmb = wParam & MK_MBUTTON;
  //inputs.rmb = wParam & MK_RBUTTON;

  //if (!inputs.lmb && !inputs.rmb && !inputs.mmb)
  //  return; // no mouse button pressed
  //inputs.ctrl = GetAsyncKeyState(VK_CONTROL);
  //inputs.shift = GetAsyncKeyState(VK_SHIFT);
  //inputs.alt = GetAsyncKeyState(VK_MENU);

  //CameraManip.mouseMove(-GET_X_LPARAM(lParam), -GET_Y_LPARAM(lParam), inputs);
	if (m_kerrMode) return;  // the Kerr camera is a fixed ZAMO looking at the hole
	m_camera->OnMouseMove(deltaX, deltaY); // the camera decides whether the view changed
}

//-----------------------------------------------------------------------------
//
// Create a vertex buffer for the plane
//
// #DXR Extra: Per-Instance Data
void D3D12HelloTriangle::CreatePlaneVB() {
  // Define the geometry for a plane.
  Vertex planeVertices[] = {
      {{-1.5f, -.8f, 01.5f}, {1.0f, 1.0f, 1.0f, 1.0f}}, // 0
      {{-1.5f, -.8f, -1.5f}, {1.0f, 1.0f, 1.0f, 1.0f}}, // 1
      {{01.5f, -.8f, 01.5f}, {1.0f, 1.0f, 1.0f, 1.0f}}, // 2
      {{01.5f, -.8f, 01.5f}, {1.0f, 1.0f, 1.0f, 1.0f}}, // 2
      {{-1.5f, -.8f, -1.5f}, {1.0f, 1.0f, 1.0f, 1.0f}}, // 1
      {{01.5f, -.8f, -1.5f}, {1.0f, 1.0f, 1.0f, 1.0f}}  // 4
  };

  const UINT planeBufferSize = sizeof(planeVertices);

  // Note: using upload heaps to transfer static data like vert buffers is not
  // recommended. Every time the GPU needs it, the upload heap will be
  // marshalled over. Please read up on Default Heap usage. An upload heap is
  // used here for code simplicity and because there are very few verts to
  // actually transfer.
  CD3DX12_HEAP_PROPERTIES heapProperty =
      CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_UPLOAD);
  CD3DX12_RESOURCE_DESC bufferResource =
      CD3DX12_RESOURCE_DESC::Buffer(planeBufferSize);
  ThrowIfFailed(m_device->CreateCommittedResource(
      &heapProperty, D3D12_HEAP_FLAG_NONE, &bufferResource, //
      D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
      IID_PPV_ARGS(&m_planeBuffer)));

  // Copy the triangle data to the vertex buffer.
  UINT8 *pVertexDataBegin;
  CD3DX12_RANGE readRange(
      0, 0); // We do not intend to read from this resource on the CPU.
  ThrowIfFailed(m_planeBuffer->Map(
      0, &readRange, reinterpret_cast<void **>(&pVertexDataBegin)));
  memcpy(pVertexDataBegin, planeVertices, sizeof(planeVertices));
  m_planeBuffer->Unmap(0, nullptr);

  // Initialize the vertex buffer view.
  m_planeBufferView.BufferLocation = m_planeBuffer->GetGPUVirtualAddress();
  m_planeBufferView.StrideInBytes = sizeof(Vertex);
  m_planeBufferView.SizeInBytes = planeBufferSize;
}

//-----------------------------------------------------------------------------
//
// #DXR Extra: Per-Instance Data
void D3D12HelloTriangle::CreateGlobalConstantBuffer() {
  // Due to HLSL packing rules, we create the CB with 9 float4 (each needs to
  // start on a 16-byte boundary)
  XMVECTOR bufferData[] = {
      // A
      XMVECTOR{1.0f, 0.0f, 0.0f, 1.0f},
      XMVECTOR{0.7f, 0.4f, 0.0f, 1.0f},
      XMVECTOR{0.4f, 0.7f, 0.0f, 1.0f},

      // B
      XMVECTOR{0.0f, 1.0f, 0.0f, 1.0f},
      XMVECTOR{0.0f, 0.7f, 0.4f, 1.0f},
      XMVECTOR{0.0f, 0.4f, 0.7f, 1.0f},

      // C
      XMVECTOR{0.0f, 0.0f, 1.0f, 1.0f},
      XMVECTOR{0.4f, 0.0f, 0.7f, 1.0f},
      XMVECTOR{0.7f, 0.0f, 0.4f, 1.0f},
  };

  // Create our buffer
  m_globalConstantBuffer = nv_helpers_dx12::CreateBuffer(
      m_device.Get(), sizeof(bufferData), D3D12_RESOURCE_FLAG_NONE,
      D3D12_RESOURCE_STATE_GENERIC_READ, nv_helpers_dx12::kUploadHeapProps);

  // Copy CPU memory to GPU
  uint8_t *pData;
  ThrowIfFailed(m_globalConstantBuffer->Map(0, nullptr, (void **)&pData));
  memcpy(pData, bufferData, sizeof(bufferData));
  m_globalConstantBuffer->Unmap(0, nullptr);
}

//-----------------------------------------------------------------------------
//
// #DXR Extra: Per-Instance Data
void D3D12HelloTriangle::CreatePerInstanceConstantBuffers() {
  // Due to HLSL packing rules, we create the CB with 9 float4 (each needs to
  // start on a 16-byte boundary)
  XMVECTOR bufferData[] = {
      // A
      XMVECTOR{1.0f, 0.0f, 0.0f, 1.0f},
      XMVECTOR{1.0f, 0.4f, 0.0f, 1.0f},
      XMVECTOR{1.f, 0.7f, 0.0f, 1.0f},

      // B
      XMVECTOR{0.0f, 1.0f, 0.0f, 1.0f},
      XMVECTOR{0.0f, 1.0f, 0.4f, 1.0f},
      XMVECTOR{0.0f, 1.0f, 0.7f, 1.0f},

      // C
      XMVECTOR{0.0f, 0.0f, 1.0f, 1.0f},
      XMVECTOR{0.4f, 0.0f, 1.0f, 1.0f},
      XMVECTOR{0.7f, 0.0f, 1.0f, 1.0f},
  };

  m_perInstanceConstantBuffers.resize(3);
  int i(0);
  for (auto &cb : m_perInstanceConstantBuffers) {
    const uint32_t bufferSize = sizeof(XMVECTOR) * 3;
    cb = nv_helpers_dx12::CreateBuffer(
        m_device.Get(), bufferSize, D3D12_RESOURCE_FLAG_NONE,
        D3D12_RESOURCE_STATE_GENERIC_READ, nv_helpers_dx12::kUploadHeapProps);
    uint8_t *pData;
    ThrowIfFailed(cb->Map(0, nullptr, (void **)&pData));
    memcpy(pData, &bufferData[i * 3], bufferSize);
    cb->Unmap(0, nullptr);
    ++i;
  }
}


//-----------------------------------------------------------------------------
//
// Create the depth buffer for rasterization. This buffer needs to be kept in a
// separate heap
//
// #DXR Extra: Depth Buffering
void D3D12HelloTriangle::CreateDepthBuffer() {

  // The depth buffer heap type is specific for that usage, and the heap
  // contents are not visible from the shaders
  m_dsvHeap = nv_helpers_dx12::CreateDescriptorHeap(
      m_device.Get(), 1, D3D12_DESCRIPTOR_HEAP_TYPE_DSV, false);

  // The depth and stencil can be packed into a single 32-bit texture buffer.
  // Since we do not need stencil, we use the 32 bits to store depth information
  // (DXGI_FORMAT_D32_FLOAT).
  D3D12_HEAP_PROPERTIES depthHeapProperties =
      CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_DEFAULT);

  D3D12_RESOURCE_DESC depthResourceDesc = CD3DX12_RESOURCE_DESC::Tex2D(
      DXGI_FORMAT_D32_FLOAT, m_width, m_height, 1, 1);
  depthResourceDesc.Flags |= D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

  // The depth values will be initialized to 1
  CD3DX12_CLEAR_VALUE depthOptimizedClearValue(DXGI_FORMAT_D32_FLOAT, 1.0f, 0);

  // Allocate the buffer itself, with a state allowing depth writes
  ThrowIfFailed(m_device->CreateCommittedResource(
      &depthHeapProperties, D3D12_HEAP_FLAG_NONE, &depthResourceDesc,
      D3D12_RESOURCE_STATE_DEPTH_WRITE, &depthOptimizedClearValue,
      IID_PPV_ARGS(&m_depthStencil)));

  // Write the depth buffer view into the depth buffer heap
  D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc = {};
  dsvDesc.Format = DXGI_FORMAT_D32_FLOAT;
  dsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
  dsvDesc.Flags = D3D12_DSV_FLAG_NONE;

  m_device->CreateDepthStencilView(
      m_depthStencil.Get(), &dsvDesc,
      m_dsvHeap->GetCPUDescriptorHandleForHeapStart());
}

// #DXR Extra: Indexed Geometry
void D3D12HelloTriangle::CreateMengerSpongeVB() {
  std::vector<Vertex> vertices;
  std::vector<UINT> indices;

  nv_helpers_dx12::GenerateMengerSponge(3, 0.75, vertices, indices);
  {
    const UINT mengerVBSize =
        static_cast<UINT>(vertices.size()) * sizeof(Vertex);

    // Note: using upload heaps to transfer static data like vert buffers is not
    // recommended. Every time the GPU needs it, the upload heap will be
    // marshalled over. Please read up on Default Heap usage. An upload heap is
    // used here for code simplicity and because there are very few verts to
    // actually transfer.
    CD3DX12_HEAP_PROPERTIES heapProperty =
        CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_UPLOAD);
    CD3DX12_RESOURCE_DESC bufferResource =
        CD3DX12_RESOURCE_DESC::Buffer(mengerVBSize);
    ThrowIfFailed(m_device->CreateCommittedResource(
        &heapProperty, D3D12_HEAP_FLAG_NONE, &bufferResource, //
        D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&m_mengerVB)));

    // Copy the triangle data to the vertex buffer.
    UINT8 *pVertexDataBegin;
    CD3DX12_RANGE readRange(
        0, 0); // We do not intend to read from this resource on the CPU.
    ThrowIfFailed(m_mengerVB->Map(
        0, &readRange, reinterpret_cast<void **>(&pVertexDataBegin)));
    memcpy(pVertexDataBegin, vertices.data(), mengerVBSize);
    m_mengerVB->Unmap(0, nullptr);

    // Initialize the vertex buffer view.
    m_mengerVBView.BufferLocation = m_mengerVB->GetGPUVirtualAddress();
    m_mengerVBView.StrideInBytes = sizeof(Vertex);
    m_mengerVBView.SizeInBytes = mengerVBSize;
  }
  {
    const UINT mengerIBSize = static_cast<UINT>(indices.size()) * sizeof(UINT);

    // Note: using upload heaps to transfer static data like vert buffers is not
    // recommended. Every time the GPU needs it, the upload heap will be
    // marshalled over. Please read up on Default Heap usage. An upload heap is
    // used here for code simplicity and because there are very few verts to
    // actually transfer.
    CD3DX12_HEAP_PROPERTIES heapProperty =
        CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_UPLOAD);
    CD3DX12_RESOURCE_DESC bufferResource =
        CD3DX12_RESOURCE_DESC::Buffer(mengerIBSize);
    ThrowIfFailed(m_device->CreateCommittedResource(
        &heapProperty, D3D12_HEAP_FLAG_NONE, &bufferResource, //
        D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&m_mengerIB)));

    // Copy the triangle data to the index buffer.
    UINT8 *pIndexDataBegin;
    CD3DX12_RANGE readRange(
        0, 0); // We do not intend to read from this resource on the CPU.
    ThrowIfFailed(m_mengerIB->Map(0, &readRange,
                                  reinterpret_cast<void **>(&pIndexDataBegin)));
    memcpy(pIndexDataBegin, indices.data(), mengerIBSize);
    m_mengerIB->Unmap(0, nullptr);

    // Initialize the index buffer view.
    m_mengerIBView.BufferLocation = m_mengerIB->GetGPUVirtualAddress();
    m_mengerIBView.Format = DXGI_FORMAT_R32_UINT;
    m_mengerIBView.SizeInBytes = mengerIBSize;

    m_mengerIndexCount = static_cast<UINT>(indices.size());
    m_mengerVertexCount = static_cast<UINT>(vertices.size());
  }
}

void D3D12HelloTriangle::CreateSphere(float const radius, unsigned int const longitude_split_count, unsigned int const latitude_split_count)
{
	auto const longitude_slice_edges_count = longitude_split_count + 1u;
	auto const latitude_slice_edges_count = latitude_split_count + 1u;
	auto const longitude_slice_vertices_count = longitude_slice_edges_count + 1u;
	auto const latitude_slice_vertices_count = latitude_slice_edges_count + 1u;
	auto const vertices_nb = longitude_slice_vertices_count * latitude_slice_vertices_count;

	auto vertices = std::vector<Vertex>(vertices_nb);

	size_t index = 0u;
	float d_theta = glm::two_pi<float>() / static_cast<float>(latitude_slice_edges_count);
	float d_phi = glm::pi<float>() / static_cast<float>(longitude_slice_edges_count);

	float phi = 0.0f;

	for (unsigned int i = 0u; i < longitude_slice_vertices_count; ++i)
	{
		float const cos_phi = std::cos(phi);
		float const sin_phi = std::sin(phi);

		float theta = 0.0f;
		for (unsigned int j = 0u; j < latitude_slice_vertices_count; ++j)
		{
			float const cos_theta = std::cos(theta);
			float const sin_theta = std::sin(theta);

			// vertex
			vertices[index].position = { radius * sin_theta * sin_phi,
				-radius * cos_phi,
				radius * cos_theta * sin_phi };

			//std::cout << "Position (x, y, z): " << "(" << vertices[index][0] << ", " << vertices[index][1] << ", " << vertices[index][2] << ")\n\n";

			// texture coordinates
			vertices[index].texcoord = { static_cast<float>(j) / (static_cast<float>(latitude_slice_vertices_count)),
				static_cast<float>(i) / (static_cast<float>(longitude_slice_vertices_count))};

			// tangent
			auto const t = glm::normalize(glm::vec3(radius * cos_theta, 0.0f, -radius * sin_theta));
			// Convert glm::vec3 to DirectX::XMFLOAT3
			DirectX::XMFLOAT3 dxTangent;
			dxTangent.x = t.x;
			dxTangent.y = t.y;
			dxTangent.z = t.z;

			// Store the result
			vertices[index].tangent = dxTangent; // assuming tangents is an array of DirectX::XMFLOAT3

			// binormal
			auto const b = glm::normalize(glm::vec3(radius * sin_theta * cos_phi, radius * sin_phi, radius * cos_theta * cos_phi));
			// Convert glm::vec3 to DirectX::XMFLOAT3
			DirectX::XMFLOAT3 dxBinormal;
			dxBinormal.x = b.x;
			dxBinormal.y = b.y;
			dxBinormal.z = b.z;
			vertices[index].binormal = dxBinormal;

			// normal
			auto const n = glm::normalize(glm::cross(t, b));
			DirectX::XMFLOAT3 dxNormal;
			dxNormal.x = n.x;
			dxNormal.y = n.y;
			dxNormal.z = n.z;
			vertices[index].normal = dxNormal;



			++index;
			theta += d_theta;
		}

		phi += d_phi;
	}

	// create index array
	auto indices = std::vector<UINT>(3u * 2u * latitude_slice_edges_count * longitude_slice_edges_count);


	// generate indices iteratively
	index = 0u;
	for (unsigned int i = 0u; i < longitude_slice_edges_count; ++i)
	{
		for (unsigned int j = 0u; j < latitude_slice_edges_count; ++j)
		{
			indices[index++] = latitude_slice_vertices_count * (i + 0u) + (j + 0u);
			indices[index++] = latitude_slice_vertices_count * (i + 0u) + (j + 1u);
			indices[index++] = latitude_slice_vertices_count * (i + 1u) + (j + 1u);

			indices[index++] = latitude_slice_vertices_count * (i + 0u) + (j + 0u);
			indices[index++] = latitude_slice_vertices_count * (i + 1u) + (j + 1u);
			indices[index++] = latitude_slice_vertices_count * (i + 1u) + (j + 0u);
		}
	}


	{
		//const UINT sphereVBSize =
		//	static_cast<UINT>(vertices.size()) * sizeof(Vertex);

		//// Note: using upload heaps to transfer static data like vert buffers is not
		//// recommended. Every time the GPU needs it, the upload heap will be
		//// marshalled over. Please read up on Default Heap usage. An upload heap is
		//// used here for code simplicity and because there are very few verts to
		//// actually transfer.
		//CD3DX12_HEAP_PROPERTIES heapProperty =
		//	CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_UPLOAD);
		//CD3DX12_RESOURCE_DESC bufferResource =
		//	CD3DX12_RESOURCE_DESC::Buffer(sphereVBSize);
		//ThrowIfFailed(m_device->CreateCommittedResource(
		//	&heapProperty, D3D12_HEAP_FLAG_NONE, &bufferResource, //
		//	D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&m_sphereMesh.vertexBuffer)));
		//// Copy the triangle data to the vertex buffer.
		//UINT8* pVertexDataBegin;
		//CD3DX12_RANGE readRange(
		//	0, 0); // We do not intend to read from this resource on the CPU.
		//ThrowIfFailed(m_sphereMesh.vertexBuffer->Map(
		//	0, &readRange, reinterpret_cast<void**>(&pVertexDataBegin)));
		//memcpy(pVertexDataBegin, vertices.data(), sphereVBSize);
		//m_sphereMesh.vertexBuffer->Unmap(0, nullptr);
		//
		//// Initialize the vertex buffer view.
		//m_sphereMesh.vertexBufferView.BufferLocation = m_sphereMesh.vertexBuffer->GetGPUVirtualAddress();
		//m_sphereMesh.vertexBufferView.StrideInBytes = sizeof(Vertex);
		//m_sphereMesh.vertexBufferView.SizeInBytes = sphereVBSize;

		//m_sphereMesh.vertexCount = static_cast<UINT>(vertices.size());

		
	}
	{
		//const UINT sphereIBSize = static_cast<UINT>(indices.size()) * sizeof(UINT);

		//// Note: using upload heaps to transfer static data like vert buffers is not
		//// recommended. Every time the GPU needs it, the upload heap will be
		//// marshalled over. Please read up on Default Heap usage. An upload heap is
		//// used here for code simplicity and because there are very few verts to
		//// actually transfer.
		//CD3DX12_HEAP_PROPERTIES heapProperty =
		//	CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_UPLOAD);
		//CD3DX12_RESOURCE_DESC bufferResource =
		//	CD3DX12_RESOURCE_DESC::Buffer(sphereIBSize);
		//ThrowIfFailed(m_device->CreateCommittedResource(
		//	&heapProperty, D3D12_HEAP_FLAG_NONE, &bufferResource, //
		//	D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&m_sphereMesh.indexBuffer)));

		//// Copy the triangle data to the index buffer.
		//UINT8* pIndexDataBegin;
		//CD3DX12_RANGE readRange(
		//	0, 0); // We do not intend to read from this resource on the CPU.
		//ThrowIfFailed(m_sphereMesh.indexBuffer->Map(0, &readRange,
		//	reinterpret_cast<void**>(&pIndexDataBegin)));
		//memcpy(pIndexDataBegin, indices.data(), sphereIBSize);
		//m_sphereMesh.indexBuffer->Unmap(0, nullptr);

		//// Initialize the index buffer view.
		//m_sphereMesh.indexBufferView.BufferLocation = m_sphereMesh.indexBuffer->GetGPUVirtualAddress();
		//m_sphereMesh.indexBufferView.Format = DXGI_FORMAT_R32_UINT;
		//m_sphereMesh.indexBufferView.SizeInBytes = sphereIBSize;

		//m_sphereMesh.indexCount = static_cast<UINT>(indices.size());

	}
	for(size_t i=0;i<indices.size();i+=3)
        field.mesh.push_back({vertices[indices[i]].position,1,vertices[indices[i+1]].position,0,vertices[indices[i+2]].position,0});
    m_sphereMesh = new Mesh(vertices, indices, m_device);
	
}


//--------------------------------------------------------------------------------------------------
// Allocate memory to hold per-instance information
// #DXR Extra - Refitting
void D3D12HelloTriangle::CreateInstancePropertiesBuffer() {
  uint32_t bufferSize = ROUND_UP(
      static_cast<uint32_t>(m_instances.size()) * sizeof(InstanceProperties),
      D3D12_CONSTANT_BUFFER_DATA_PLACEMENT_ALIGNMENT);

  // Create the constant buffer for all matrices
  m_instanceProperties = nv_helpers_dx12::CreateBuffer(
      m_device.Get(), bufferSize, D3D12_RESOURCE_FLAG_NONE,
      D3D12_RESOURCE_STATE_GENERIC_READ, nv_helpers_dx12::kUploadHeapProps);
}

//--------------------------------------------------------------------------------------------------
// Copy the per-instance data into the buffer
// #DXR Extra - Refitting
void D3D12HelloTriangle::UpdateInstancePropertiesBuffer() {
  InstanceProperties *current = nullptr;
  CD3DX12_RANGE readRange(
      0, 0); // We do not intend to read from this resource on the CPU.
  ThrowIfFailed(m_instanceProperties->Map(0, &readRange,
                                          reinterpret_cast<void **>(&current)));
  for (const auto &inst : m_instances) {
    current->objectToWorld = inst.second;
    current++;
  }
  m_instanceProperties->Unmap(0, nullptr);
}




void D3D12HelloTriangle::loadOBJ()
{
	// Initialize Loader
	objl::Loader Loader;

	// Load .obj File
	bool loadout = Loader.LoadFile("uploads_files_2787791_Mercedes+Benz+GLS+580.obj");

	// Check to see if it loaded

	// If so continue
	if (loadout)
	{
		// Create/Open e1Out.txt
		std::ofstream file("e1Out.txt");

		// Go through each loaded mesh and out its contents
		for (int i = 0; i < Loader.LoadedMeshes.size(); i++)
		{
			// Copy one of the loaded meshes to be our current mesh
			objl::Mesh curMesh = Loader.LoadedMeshes[i];

			// Print Mesh Name
			file << "Mesh " << i << ": " << curMesh.MeshName << "\n";

			// Print Vertices
			file << "Vertices:\n";

			// Go through each vertex and print its number,
			//  position, normal, and texture coordinate
			for (int j = 0; j < curMesh.Vertices.size(); j++)
			{
				file << "V" << j << ": " <<
					"P(" << curMesh.Vertices[j].Position.X << ", " << curMesh.Vertices[j].Position.Y << ", " << curMesh.Vertices[j].Position.Z << ") " <<
					"N(" << curMesh.Vertices[j].Normal.X << ", " << curMesh.Vertices[j].Normal.Y << ", " << curMesh.Vertices[j].Normal.Z << ") " <<
					"TC(" << curMesh.Vertices[j].TextureCoordinate.X << ", " << curMesh.Vertices[j].TextureCoordinate.Y << ")\n";
			}

			// Print Indices
			file << "Indices:\n";

			// Go through every 3rd index and print the
			//	triangle that these indices represent
			for (int j = 0; j < curMesh.Indices.size(); j += 3)
			{
				file << "T" << j / 3 << ": " << curMesh.Indices[j] << ", " << curMesh.Indices[j + 1] << ", " << curMesh.Indices[j + 2] << "\n";
			}

			// Print Material
			file << "Material: " << curMesh.MeshMaterial.name << "\n";
			file << "Ambient Color: " << curMesh.MeshMaterial.Ka.X << ", " << curMesh.MeshMaterial.Ka.Y << ", " << curMesh.MeshMaterial.Ka.Z << "\n";
			file << "Diffuse Color: " << curMesh.MeshMaterial.Kd.X << ", " << curMesh.MeshMaterial.Kd.Y << ", " << curMesh.MeshMaterial.Kd.Z << "\n";
			file << "Specular Color: " << curMesh.MeshMaterial.Ks.X << ", " << curMesh.MeshMaterial.Ks.Y << ", " << curMesh.MeshMaterial.Ks.Z << "\n";
			file << "Specular Exponent: " << curMesh.MeshMaterial.Ns << "\n";
			file << "Optical Density: " << curMesh.MeshMaterial.Ni << "\n";
			file << "Dissolve: " << curMesh.MeshMaterial.d << "\n";
			file << "Illumination: " << curMesh.MeshMaterial.illum << "\n";
			file << "Ambient Texture Map: " << curMesh.MeshMaterial.map_Ka << "\n";
			file << "Diffuse Texture Map: " << curMesh.MeshMaterial.map_Kd << "\n";
			file << "Specular Texture Map: " << curMesh.MeshMaterial.map_Ks << "\n";
			file << "Alpha Texture Map: " << curMesh.MeshMaterial.map_d << "\n";
			file << "Bump Map: " << curMesh.MeshMaterial.map_bump << "\n";

			// Leave a space to separate from the next mesh
			file << "\n";
		}

		// Close File
		file.close();
	}
	// If not output an error
	else
	{
		// Create/Open e1Out.txt
		std::ofstream file("e1Out.txt");

		// Output Error
		file << "Failed to Load File. May have failed to find it or it was not an .obj file.\n";

		// Close File
		file.close();
	}
}

