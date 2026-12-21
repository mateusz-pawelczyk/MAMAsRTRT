#pragma once
#include <DirectXMath.h>
#include <vector>
using K2Vec = DirectX::XMFLOAT3;
struct K2Prim { K2Vec p0; unsigned kind; K2Vec p1; unsigned mat; K2Vec p2; unsigned obj; };
struct K2Node { K2Vec lo; unsigned first; K2Vec hi; unsigned count; };
struct K2Mat {
    K2Vec albedo; unsigned type;
    K2Vec emission; float ior;
    float rough; unsigned legacy; DirectX::XMFLOAT2 pad;
};
struct K2Constants {
    float cM, cA, cRplus; unsigned cMode;
    K2Vec cEye; float cFocal;
    K2Vec cRight; unsigned cWidth;
    K2Vec cUp; unsigned cHeight;
    K2Vec cFwd; unsigned cFrame;
    K2Vec cWorldX; float cSkyRadius;
    K2Vec cWorldY; float cEscapeR;
    K2Vec cWorldZ; float cRtol;
    unsigned cNodeCount, cPrimCount, cMaxBounce, cSpp;
    unsigned cTargetObj, cView, cFlags; float cAtol;
    float cExposure, cAeye; unsigned cInspectX, cInspectY;
    unsigned cMaxSteps, cTestRay, cAccumulate, cSeed;
};
static_assert(sizeof(K2Constants)==192 && sizeof(K2Prim)==48 && sizeof(K2Node)==32 && sizeof(K2Mat)==48,"shader ABI");
void K2Build(std::vector<K2Prim>&, std::vector<K2Node>&);
