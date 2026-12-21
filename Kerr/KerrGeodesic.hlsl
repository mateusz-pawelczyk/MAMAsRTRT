// KerrGeodesic.hlsl - one null geodesic per pixel (centre + optional sub-pixel jitter),
// raw result in RGBA32F (PRUEFUNG convention). The same shader serves the interactive
// view (texture array, one slice per supersampling layer) and the measurement capture.
#include "KerrMath.hlsli"

cbuffer KerrGeoCB : register(b0)
{
    uint2 cbA, cbSinI, cbCosI, cbKL, cbKE0, cbKE1, cbKTh, cbFocal;   // doubles as (lo, hi)
    float cbWidth, cbHeight, cbR, cbRIn;
    float cbROut, cbRPlus, cbRMinus, cbDisk;
    float2 cbJitter; uint cbLayer; uint cbPad;
};

RWTexture2DArray<float4> gGeo : register(u0);

[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= (uint)cbWidth || id.y >= (uint)cbHeight) return;
    KerrFrame f;
    f.a = asdouble(cbA.x, cbA.y);
    f.sinI = asdouble(cbSinI.x, cbSinI.y);
    f.cosI = asdouble(cbCosI.x, cbCosI.y);
    f.kL = asdouble(cbKL.x, cbKL.y);
    f.kE0 = asdouble(cbKE0.x, cbKE0.y);
    f.kE1 = asdouble(cbKE1.x, cbKE1.y);
    f.kTh = asdouble(cbKTh.x, cbKTh.y);
    f.focal = asdouble(cbFocal.x, cbFocal.y);
    f.width = cbWidth; f.height = cbHeight; f.R = cbR;
    f.rIn = cbRIn; f.rOut = cbROut; f.rPlus = cbRPlus; f.rMinus = cbRMinus;
    f.disk = cbDisk > 0.5f;
    KerrRay ray = KerrTrace(float2(id.xy) + 0.5f + cbJitter, f);
    float4 res = ray.result;
    // all stored values must be finite; anything else is reported as numerically open
    if (any(isnan(res)) || any(isinf(res))) res = float4(-2.0f, 0.0f, 0.0f, 0.0f);
    gGeo[uint3(id.xy, cbLayer)] = res;
}
