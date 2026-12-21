// Combined renderer and capture adapter. All paths use the same integrator,
// BVH, interface update and event ordering. One sample per dispatch.
#include "K2Trace.hlsli"

struct K2Event {
    float3 x; float dt;
    float3 pin; float n;
    float3 pout; float R;
    float g; uint obj; uint action; uint kind;
    uint steps, rejects, candidates, unsafe;
};
RWStructuredBuffer<float4> hdr : register(u0);
RWStructuredBuffer<uint> pixels : register(u1);
RWStructuredBuffer<K2Event> events : register(u2);

uint K2Hash(uint x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    return x ^ (x >> 16);
}
float K2Rand(uint key, uint dim)
{
    return (K2Hash(key + dim * 0x9e3779b9u) >> 8) * (1.0 / 16777216.0);
}

float3 K2Class(K2Hit hit, uint obj, K2Mat mat, uint steps)
{
    if (!hit.kind) return float3(1,0,1);
    if (cView == K2V_STEPS) return saturate(steps / float3(140,70,30));
    if (hit.kind == K2_HIT_HORIZON) return 0;
    if (hit.kind == K2_HIT_SKY) return float3(.14,.20,.31);
    if (obj == cTargetObj) return float3(1,.17,.01);
    if (cView == K2V_OBJECTID) {
        uint h = K2Hash(obj + 1);
        return .035 + .36 * ((uint3(h,h>>8,h>>16) & 255u) / 255.0);
    }
    float3 color = mat.albedo;
    if (mat.type == K2_MAT_GLASS) color = float3(.1,.8,1);
    if (mat.type == K2_MAT_EMITTER) color = mat.emission;
    return (.1 + color) * (.2 + .8 * abs(dot(normalize(hit.grad),normalize(hit.p))));
}

#include "K2Scatter.hlsli"

[numthreads(8,8,1)]
void main(uint3 id : SV_DispatchThreadID)
{
    uint2 xy = id.xy;
    if (xy.x >= cWidth || xy.y >= cHeight) return;
    uint idx = xy.x + xy.y * cWidth;
    bool test = cMode == 2;
    bool mask = cMode == 1;
    bool inspect = test || (!mask && all(xy == uint2(cInspectX,cInspectY)));
    uint key = K2Hash(K2Hash(idx) + K2Hash(cSeed) + cFrame);
    float2 uv = xy + .5 - .5 * float2(cWidth,cHeight);
    if (cFrame && cMode == 0 && cView == K2V_SHADED)
        uv += float2(K2Rand(key,0),K2Rand(key,1)) - .5;
    float3 d = normalize(test ? cFwd : cFwd*cFocal + cRight*uv.x - cUp*uv.y);
    K2Field eye = K2GetField(cEye,cM,cA);
    K2Ray ray = (K2Ray)0;
    ray.x = cEye;
    ray.n = test ? cFocal : 1;
    if (cMode == 3 || cMode == 0) ray.n = K2Medium(cEye,K2_NO_PRIM,false);
    ray.p = K2CovectorFromLocal(d,ray.n,eye);
    ray.lastPrim = K2_NO_PRIM;

    float3 beta = 1, color = 0;
    uint branches = cTestRay;
    uint count = 0;
    bool open = true;
    [loop] for (uint b=0; b < cMaxBounce; ++b) {
        K2Stats stats = (K2Stats)0;
        K2Hit hit = K2TraceSegment(ray,stats);
        if (mask) {
            pixels[idx] = hit.kind == K2_HIT_PRIM ? 2 : hit.kind == K2_HIT_SKY ? 0 :
                          hit.kind == K2_HIT_HORIZON ? 1 : 255;
            return;
        }
        K2Mat mat = (K2Mat)0;
        uint obj = hit.prim;
        if (hit.kind == K2_HIT_PRIM) {
            K2Prim pr = gPrims[hit.prim];
            obj = pr.obj;
            mat = gMats[pr.mat];
        }
        if (!test && cView != K2V_SHADED && b == 0) {
            color = K2Class(hit,obj,mat,stats.steps);
            if (!inspect) { open = !hit.kind; break; }
        }
        K2Field f = K2GetField(ray.x,cM,cA);
        float aSrc = (hit.kind == K2_HIT_SKY && cSkyRadius <= 0) ? 1 : f.A;
        float g2 = max(aSrc / eye.A,0);
        float R = 0;
        uint act = 72; // H
        bool done = true;
        if (hit.kind == K2_HIT_PRIM && mat.type != K2_MAT_EMITTER && mat.type != K2_MAT_STOP) {
            done = !K2Scatter(ray,hit,f,mat,K2Hash(key + b*0x85ebca6bu),branches,beta,R,act);
        } else if (cView == K2V_SHADED) {
            float3 source = mat.emission;
            if (hit.kind == K2_HIT_SKY) {
                float3 dir = normalize(K2Rhs(ray.x,ray.p,ray.n,cM,cA).xdot);
                source = lerp(1.0.xxx,float3(.5,.7,1),.5*(dot(cWorldY,dir)+1));
            }
            color = source * beta * (g2*g2);
        }
        if (!test && !done && b >= 4) {
            float survive = clamp(max(beta.r,max(beta.g,beta.b))*ray.n*ray.n,.05,b>=12 ? .87 : .95);
            if (K2Rand(key,8*b+7) >= survive) done = true;
            else beta /= survive;
        }
        if (inspect && count < 127) {
            K2Event e;
            e.x = ray.x; e.dt = ray.D;
            e.pin = hit.p; e.n = ray.n;
            e.pout = ray.p; e.R = R;
            e.g = sqrt(g2); e.obj = obj; e.action = act;
            e.kind = hit.kind ? hit.kind : 4;
            e.steps = stats.steps; e.rejects = stats.rejects;
            e.candidates = stats.candidates; e.unsafe = stats.unsafe;
            events[count++] = e;
        }
        if (done) { open = !hit.kind; break; }
    }
    if (inspect) events[count] = (K2Event)0;
    if (test) return;
    // Energy audit: export untonemapped red radiance and flag incomplete paths.
    if (cMode == 3) { pixels[idx] = asuint(open ? -1.0 : color.r); return; }
    if (cView == K2V_SHADED) {
        float4 avg = float4(color, open ? 1 : 0);
        if (cAccumulate && cFrame)
            avg = lerp(hdr[idx],avg,1.0/(cFrame+1));
        hdr[idx] = avg;
        color = max(0,avg.rgb*cExposure);
        color = color / (1 + color);
    }
    if (open && (cFlags & K2F_SHOW_OPEN)) color = float3(1,0,1);
    uint3 rgb = uint3(255 * pow(saturate(color),1/2.2) + .5);
    pixels[idx] = rgb.x | rgb.y<<8 | rgb.z<<16 | 0xff000000u;
}

