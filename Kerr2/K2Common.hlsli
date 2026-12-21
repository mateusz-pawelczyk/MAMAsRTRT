// K2Common.hlsli - shared GPU data layout of the combined Kerr scene (must match Kerr2/K2Scene.h).
#ifndef K2_COMMON_HLSLI
#define K2_COMMON_HLSLI

// Primitive: sphere (p0 = centre, p1.x = radius) or triangle (p0, p1, p2). KS coordinates relative to the hole.
#define K2_PRIM_SPHERE   0u
#define K2_PRIM_TRIANGLE 1u
struct K2Prim
{
    float3 p0; uint kind;
    float3 p1; uint mat;     // material index
    float3 p2; uint obj;     // object id (sphere instance index, ground, mesh sphere ...)
};

// BVH node: count > 0 leaf with prims [first, first + count), else interior with children left, left + 1.
struct K2Node
{
    float3 lo; uint first;
    float3 hi; uint count;
};

// Material types
#define K2_MAT_LAMBERT  0u
#define K2_MAT_METAL    1u   // conductor, GGX roughness alpha = rough (0 = ideal mirror)
#define K2_MAT_GLASS    2u   // lossless dielectric, index ior
#define K2_MAT_EMITTER  3u   // emits 'emission' (radiance), absorbs
#define K2_MAT_STOP     4u   // test: absorbing measurement surface
#define K2_MAT_MIRROR   5u   // test: ideal mirror
struct K2Mat
{
    float3 albedo; uint type;
    float3 emission; float ior;
    float rough; uint legacy; float2 pad;
};

// Constant buffer (b0). Layout mirrored by K2Constants in K2Scene.h (16-byte rows).
cbuffer K2CB : register(b0)
{
    float  cM;          float  cA;          float  cRplus;      uint   cMode;
    float3 cEye;        float  cFocal;      // eye in KS coordinates, focal length in pixels
    float3 cRight;      uint   cWidth;      // camera triad in KS coordinates (orthonormal in the local frame)
    float3 cUp;         uint   cHeight;
    float3 cFwd;        uint   cFrame;
    float3 cWorldX;     float  cSkyRadius;  // rows of U^T: world direction = (dot(cWorldX,k), dot(cWorldY,k), dot(cWorldZ,k))
    float3 cWorldY;     float  cEscapeR;    // escape radius for an infinite sky
    float3 cWorldZ;     float  cRtol;
    uint   cNodeCount;  uint   cPrimCount;  uint   cMaxBounce;  uint   cSpp;
    uint   cTargetObj;  uint   cView;       uint   cFlags;      float  cAtol;
    float  cExposure;   float  cAeye;       uint   cInspectX;   uint   cInspectY;
    uint   cMaxSteps;   uint   cTestRay;    uint   cAccumulate; uint   cSeed;
};

// cFlags
#define K2F_GRAVITY      1u   // informational (M is already 0 when off)
#define K2F_LEGACY_MAT   2u   // reproduce the old empirical DXR material shaders (flat comparison)
#define K2F_SHOW_OPEN    4u

// Views (cView)
#define K2V_SHADED   0u
#define K2V_OBJECTID 1u
#define K2V_HITCLASS 2u   // temporary hit-class colouring (first event)
#define K2V_STEPS    3u   // integration cost per pixel

#endif
