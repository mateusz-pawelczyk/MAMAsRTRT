// KerrRenderer.h - interactive Kerr black-hole mode (compute shaders, no DXR).
//
// Pipeline per frame
//   1. KerrGeodesic.hlsl (only when the geometry changed or supersampling layers are missing):
//      one null geodesic per pixel and layer -> RGBA32F texture array (raw data).
//   2. KerrShade.hlsl (every frame): averages all valid layers into an RGBA8 image, evaluating
//      the animated spot at the current reception phase -> copied to the back buffer.
// Geometry cache key: spin, inclination, disk on/off, resolution. Changing it invalidates all
// layers, so old data can never leak into a new pose (no ghosting).
//
// Measurement: Capture() runs the very same geodesic shader at 960x540 into a separate texture,
// reads it back after a fence and writes raw float32 RGBA (PRUEFUNG.md).
#pragma once

#include "../stdafx.h"
#include <string>
#include <vector>

class KerrRenderer
{
public:
    static constexpr UINT kMaxLayers = 8;

    struct Pose
    {
        double a = 0.94;          // spin a/M, 0 .. 0.99
        double inclDeg = 74.0;    // camera inclination from +z, 3 .. 89 deg
        double R = 20.0;          // camera radius (fixed in this version)
        double fovYDeg = 60.0;    // vertical field of view
    };
    enum View { ViewMain = 0, ViewSkyGrid = 1, ViewRedshift = 2, ViewDelay = 3 };

    void Init(ID3D12Device5* device, ID3D12CommandQueue* queue, UINT width, UINT height);
    bool EnsureResources(std::string* err);   // creates the large buffers on first use

    // Input (only while Kerr mode is active)
    void OnKeyDown(UINT8 key);
    void OnKeyUp(UINT8 key);
    void ReleaseKeys();

    void Update(double dtSeconds);
    // Records the Kerr frame. backBuffer must be in RENDER_TARGET state; it is left there.
    void Record(ID3D12GraphicsCommandList4* cl, ID3D12Resource* backBuffer);
    // Call after the frame's fence completed (reads GPU timestamps).
    void AfterFrame(double cpuFrameMs);
    std::wstring Title(double fps) const;
    std::string StatsLine() const;

    // Synchronous capture of raw geodesic data (960x540 by default). Returns false on error.
    bool Capture(const std::wstring& file, const Pose& pose, bool disk, UINT w, UINT h, std::string* err);
    // Benchmark: drives the pose itself and writes results; returns true while running.
    void StartBench(const std::wstring& outDir);
    bool BenchFinished() const { return m_bench.state == BenchState::Done; }
    int  BenchExitCode() const { return m_bench.exitCode; }

    void Invalidate() { m_validLayers = 0; m_dirty = true; }

    // Offline image check: one view, all supersampling layers, written as 24-bit BMP.
    struct Shot { View view = ViewMain; Pose pose; double phase = 3.8; bool emissionTime = true; };
    bool Snapshot(const std::wstring& file, const Shot& shot, std::string* err);

    // Cache check: reads back geodesic layer 0 (pixel centres of the current pose) and compares it
    // bit for bit with a fresh, independent computation of the same pose. Returns mismatching pixels.
    long long VerifyCacheAgainstRecompute(std::string* report);
    UINT ValidLayers() const { return m_validLayers; }
    const Pose& CurrentPose() const { return m_pose; }

private:
    struct GeoConstants;
    void CompileShaders();
    void CreateResources();
    void FillGeoConstants(GeoConstants& c, const Pose& p, bool disk, UINT w, UINT h, UINT layer, float jx, float jy) const;
    void DispatchGeodesics(ID3D12GraphicsCommandList4* cl, UINT layer);
    void DispatchShade(ID3D12GraphicsCommandList4* cl);
    void ResetPhase();

    ID3D12Device5* m_device = nullptr;
    ID3D12CommandQueue* m_queue = nullptr;
    UINT m_width = 0, m_height = 0;

    Microsoft::WRL::ComPtr<ID3D12RootSignature> m_rootSig;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> m_geoPso, m_shadePso;
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> m_heap;
    UINT m_descSize = 0;
    Microsoft::WRL::ComPtr<ID3D12Resource> m_geo;      // RGBA32F, width x height x kMaxLayers, always UAV
    Microsoft::WRL::ComPtr<ID3D12Resource> m_out;      // RGBA8, COPY_SOURCE between frames
    Microsoft::WRL::ComPtr<ID3D12QueryHeap> m_queryHeap;
    Microsoft::WRL::ComPtr<ID3D12Resource> m_queryReadback;
    double m_tsPeriodMs = 0.0;

    // state
    Pose m_pose;
    View m_view = ViewMain;
    bool m_dirty = true;
    UINT m_validLayers = 0;
    UINT m_layersThisFrame = 0;
    bool m_geoThisFrame = false;
    double m_phase = 0.0;          // reception phase of the spot relative to the camera (rad)
    double m_simTime = 0.0;        // BL coordinate time of reception (t_g)
    double m_timeScale = 30.0;     // t_g per real second
    bool m_paused = false;
    bool m_useEmissionTime = true;
    bool m_showOpen = false;
    bool m_colorBar = true;
    float m_exposure = 1.0f;
    bool m_keys[256] = {};
    double m_lastGeoMs = 0.0, m_lastShadeMs = 0.0, m_lastCpuMs = 0.0;
    UINT m_lastGeoLayers = 0;

    // benchmark
    enum class BenchState { Off, WarmUp, Sweep, Animate, Done };
    struct Bench
    {
        BenchState state = BenchState::Off;
        int frame = 0;
        std::wstring dir;
        std::vector<double> sweepGeo, sweepShade, sweepCpu, animShade, animCpu, layerGeo;
        int exitCode = 0;
    } m_bench;
    void BenchStep();
    void BenchRecord();
};
