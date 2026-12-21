// K2Trace.hlsli - one free ray segment: adaptive Dormand-Prince 5(4) on the KS Hamiltonian, conservative
// candidate search along the curved path and exact event location (PHYSIK.md §6).
//
// Every primary or secondary segment ends at the FIRST event actually reached on the curved path:
// a scene primitive, the horizon, the sky (finite test sphere or escape to infinity), or 'unresolved'.
#ifndef K2_TRACE_HLSLI
#define K2_TRACE_HLSLI

#include "K2Common.hlsli"
#include "K2Physics.hlsli"

StructuredBuffer<K2Prim> gPrims : register(t0);
StructuredBuffer<K2Node> gNodes : register(t1);
StructuredBuffer<K2Mat>  gMats  : register(t2);

#define K2_HIT_NONE    0u   // unresolved (step budget, numerical failure) - never shown as sky or horizon
#define K2_HIT_PRIM    1u
#define K2_HIT_HORIZON 2u
#define K2_HIT_SKY     3u

#define K2_NO_PRIM 0xFFFFFFFFu
#define K2_PRIM_HORIZON 0xFFFFFFFEu
#define K2_PRIM_SKY     0xFFFFFFFDu

struct K2Ray
{
    float3 x;        // position (KS)
    float3 p;        // spatial covector, p_T = +1
    float  D;        // accumulated KS time delay
    float  n;        // refractive index of the current medium
    uint   lastPrim; // primitive of the previous event (its contact is suppressed at lambda ~ 0)
    // A flat spherical billiard conserves tangential momentum at every
    // reflection. Store its critical discriminant across consecutive chords.
    uint flatSphere;
    float flatOutside, flatRad;
    float  lastSide; // +1: leaving it towards F > 0, -1: towards F < 0
};

struct K2Hit
{
    uint   kind;
    uint   prim;
    float3 x, p;     // state at the event (before any interface update)
    float  D;
    float3 grad;     // grad F at the event (outward for spheres)
};

struct K2Stats
{
    uint steps, rejects, candidates, unsafe;
};

// --------------------------------------------------------------------------------------------
// Dormand-Prince 5(4) with Hairer's 4th-order continuous extension (positions only).
struct K2Step
{
    float3 x1, p1; float D1;
    float3 k7x, k7p; float k7D;       // f(y1) (FSAL)
    float3 rc2, rc3, rc4, rc5;        // dense output of the position: y(t) = x0 + t (rc2 + (1-t)(rc3 + t(rc4 + (1-t) rc5)))
    float err;
};

// One step of size h from (x0,p0,D0) with k1 = f(y0). M, a, n constant on the step.
K2Step K2DopriStep(float3 x0, float3 p0, float D0, K2Deriv k1, float h, float n, float M, float a,
                   float rtol, float atol)
{
    const float a21 = 1.0f / 5.0f;
    const float a31 = 3.0f / 40.0f, a32 = 9.0f / 40.0f;
    const float a41 = 44.0f / 45.0f, a42 = -56.0f / 15.0f, a43 = 32.0f / 9.0f;
    const float a51 = 19372.0f / 6561.0f, a52 = -25360.0f / 2187.0f, a53 = 64448.0f / 6561.0f, a54 = -212.0f / 729.0f;
    const float a61 = 9017.0f / 3168.0f, a62 = -355.0f / 33.0f, a63 = 46732.0f / 5247.0f, a64 = 49.0f / 176.0f,
                a65 = -5103.0f / 18656.0f;
    const float b1 = 35.0f / 384.0f, b3 = 500.0f / 1113.0f, b4 = 125.0f / 192.0f, b5 = -2187.0f / 6784.0f,
                b6 = 11.0f / 84.0f;
    const float e1 = 71.0f / 57600.0f, e3 = -71.0f / 16695.0f, e4 = 71.0f / 1920.0f, e5 = -17253.0f / 339200.0f,
                e6 = 22.0f / 525.0f, e7 = -1.0f / 40.0f;
    const float d1 = -12715105075.0f / 11282082432.0f, d3 = 87487479700.0f / 32700410799.0f,
                d4 = -10690763975.0f / 1880347072.0f, d5 = 701980252875.0f / 199316789632.0f,
                d6 = -1453857185.0f / 822651844.0f, d7 = 69997945.0f / 29380423.0f;

    K2Deriv k2 = K2Rhs(x0 + h * (a21 * k1.xdot), p0 + h * (a21 * k1.pdot), n, M, a);
    K2Deriv k3 = K2Rhs(x0 + h * (a31 * k1.xdot + a32 * k2.xdot), p0 + h * (a31 * k1.pdot + a32 * k2.pdot), n, M, a);
    K2Deriv k4 = K2Rhs(x0 + h * (a41 * k1.xdot + a42 * k2.xdot + a43 * k3.xdot),
                       p0 + h * (a41 * k1.pdot + a42 * k2.pdot + a43 * k3.pdot), n, M, a);
    K2Deriv k5 = K2Rhs(x0 + h * (a51 * k1.xdot + a52 * k2.xdot + a53 * k3.xdot + a54 * k4.xdot),
                       p0 + h * (a51 * k1.pdot + a52 * k2.pdot + a53 * k3.pdot + a54 * k4.pdot), n, M, a);
    K2Deriv k6 = K2Rhs(x0 + h * (a61 * k1.xdot + a62 * k2.xdot + a63 * k3.xdot + a64 * k4.xdot + a65 * k5.xdot),
                       p0 + h * (a61 * k1.pdot + a62 * k2.pdot + a63 * k3.pdot + a64 * k4.pdot + a65 * k5.pdot),
                       n, M, a);
    K2Step s;
    float3 dx = h * (b1 * k1.xdot + b3 * k3.xdot + b4 * k4.xdot + b5 * k5.xdot + b6 * k6.xdot);
    float3 dp = h * (b1 * k1.pdot + b3 * k3.pdot + b4 * k4.pdot + b5 * k5.pdot + b6 * k6.pdot);
    float  dD = h * (b1 * k1.Ddot + b3 * k3.Ddot + b4 * k4.Ddot + b5 * k5.Ddot + b6 * k6.Ddot);
    s.x1 = x0 + dx; s.p1 = p0 + dp; s.D1 = D0 + dD;
    K2Deriv k7 = K2Rhs(s.x1, s.p1, n, M, a);
    s.k7x = k7.xdot; s.k7p = k7.pdot; s.k7D = k7.Ddot;

    float3 ex = h * (e1 * k1.xdot + e3 * k3.xdot + e4 * k4.xdot + e5 * k5.xdot + e6 * k6.xdot + e7 * k7.xdot);
    float3 ep = h * (e1 * k1.pdot + e3 * k3.pdot + e4 * k4.pdot + e5 * k5.pdot + e6 * k6.pdot + e7 * k7.pdot);
    float  eD = h * (e1 * k1.Ddot + e3 * k3.Ddot + e4 * k4.Ddot + e5 * k5.Ddot + e6 * k6.Ddot + e7 * k7.Ddot);
    float3 sx = atol + rtol * max(abs(x0), abs(s.x1));
    float3 sp = atol + rtol * max(abs(p0), abs(s.p1));
    float  sD = atol + rtol * max(abs(D0), abs(s.D1));
    float3 qx = ex / sx, qp = ep / sp;
    s.err = max(max(max(abs(qx.x), abs(qx.y)), max(abs(qx.z), abs(qp.x))),
                max(max(abs(qp.y), abs(qp.z)), abs(eD / sD)));

    s.rc2 = dx;
    s.rc3 = h * k1.xdot - dx;
    s.rc4 = dx - h * k7.xdot - s.rc3;
    s.rc5 = h * (d1 * k1.xdot + d3 * k3.xdot + d4 * k4.xdot + d5 * k5.xdot + d6 * k6.xdot + d7 * k7.xdot);
    return s;
}

// Dense position and its derivative with respect to t in [0, 1] (multiply by 1/h for d/dlambda).
void K2Dense(float3 x0, K2Step s, float t, out float3 y, out float3 dy)
{
    float u = 1.0f - t;
    float3 i4 = s.rc4 + u * s.rc5;
    float3 i3 = s.rc3 + t * i4;
    float3 i2 = s.rc2 + u * i3;
    y = x0 + t * i2;
    float3 di4 = -s.rc5;
    float3 di3 = i4 + t * di4;
    float3 di2 = -i3 + u * di3;
    dy = i2 + t * di2;
}

// --------------------------------------------------------------------------------------------
// Implicit surface of a candidate: F and dF/dt along the dense output.
struct K2Surf
{
    uint kind;     // 0 sphere / sky sphere (C, R2, sgn), 1 plane, 2 horizon ellipsoid
    float3 c;      // centre or plane point
    float3 nrm;    // plane normal (kind 1) or ellipsoid weights (kind 2)
    float R2;      // radius^2 (kind 0)
    float sgn;     // +1: F = |y-c|^2 - R2, -1: F = R2 - |y-c|^2 (sky seen from inside)
};

void K2SurfEval(K2Surf S, float3 y, float3 dy, out float F, out float dF)
{
    if (S.kind == 0u) {
        float3 d = y - S.c;
        F = S.sgn * (dot(d, d) - S.R2);
        dF = S.sgn * 2.0f * dot(d, dy);
    } else if (S.kind == 1u) {
        F = dot(S.nrm, y - S.c);
        dF = dot(S.nrm, dy);
    } else {
        float3 w = S.nrm;
        F = dot(w * y, y) - 1.0f;
        dF = 2.0f * dot(w * y, dy);
    }
}

float3 K2SurfGrad(K2Surf S, float3 y)
{
    if (S.kind == 0u) return S.sgn * 2.0f * (y - S.c);
    if (S.kind == 1u) return S.nrm;
    return 2.0f * S.nrm * y;
}

// Earliest t in (tLo, tHi] where F changes sign on the dense path. forcedSign != 0: the side the
// ray is known to move into at t = 0 (just-left contact), so the root at t ~ 0 does not count.
// Interior extrema are isolated (F' changes sign) so that an entry and exit within one interval are found.
bool K2FirstRoot(K2Surf S, float3 x0, K2Step st, float tLo, float tHi, float forcedSign, out float tRoot)
{
    const int K = 8;
    float3 y, dy;
    float Fa, dFa;
    K2Dense(x0, st, tLo, y, dy);
    K2SurfEval(S, y, dy, Fa, dFa);
    float sa = (forcedSign != 0.0f) ? forcedSign : (Fa >= 0.0f ? 1.0f : -1.0f);
    float ta = tLo;
    tRoot = 0.0f;
    [loop] for (int k = 1; k <= K; ++k) {
        float tb = min(tHi, (float)k / K);
        if (tb <= ta) continue;
        float Fb, dFb;
        K2Dense(x0, st, tb, y, dy);
        K2SurfEval(S, y, dy, Fb, dFb);
        float lo = ta, hi = tb;
        // Include a transversal endpoint. A zero with zero derivative may be
        // a tangent and must not invert the medium.
        bool bracket = Fb * sa < 0.0f || (Fb == 0.0f && dFb * sa < 0.0f);
        if (!bracket && sa * dFa < 0.0f && sa * dFb > 0.0f) {
            // F moves towards zero and back inside (ta, tb): locate the extremum
            float l = ta, r = tb;
            [loop] for (int it = 0; it < 22; ++it) {
                float m = 0.5f * (l + r);
                float Fm, dFm;
                K2Dense(x0, st, m, y, dy);
                K2SurfEval(S, y, dy, Fm, dFm);
                if (sa * dFm < 0.0f) l = m; else r = m;
            }
            float Fm, dFm;
            K2Dense(x0, st, 0.5f * (l + r), y, dy);
            K2SurfEval(S, y, dy, Fm, dFm);
            if (Fm * sa < 0.0f) { bracket = true; hi = 0.5f * (l + r); }
        }
        if (bracket) {
            [loop] for (int it = 0; it < 26; ++it) {
                float m = 0.5f * (lo + hi);
                float Fm, dFm;
                K2Dense(x0, st, m, y, dy);
                K2SurfEval(S, y, dy, Fm, dFm);
                if (Fm * sa > 0.0f) lo = m; else hi = m;
            }
            tRoot = hi;
            return true;
        }
        if (tb >= tHi) break;
        ta = tb; Fa = Fb; dFa = dFb;
    }
    return false;
}

// --------------------------------------------------------------------------------------------
// Conservative tests against the segment x0 -> x1 inflated by rho.
bool K2SegBox(float3 x0, float3 dx, float3 lo, float3 hi)
{
    float t0 = 0.0f, t1 = 1.0f;
    [unroll] for (int i = 0; i < 3; ++i) {
        if (abs(dx[i]) < 1e-30f) {
            if (x0[i] < lo[i] || x0[i] > hi[i]) return false;
        } else {
            float inv = 1.0f / dx[i];
            float ta = (lo[i] - x0[i]) * inv, tb = (hi[i] - x0[i]) * inv;
            t0 = max(t0, min(ta, tb));
            t1 = min(t1, max(ta, tb));
        }
    }
    return t0 <= t1;
}

float K2SegPointDist(float3 x0, float3 dx, float3 c)
{
    float dd = dot(dx, dx);
    float t = dd > 0.0f ? saturate(dot(c - x0, dx) / dd) : 0.0f;
    return length(x0 + t * dx - c);
}

K2Surf K2PrimSurf(K2Prim pr)
{
    K2Surf S;
    if (pr.kind == K2_PRIM_SPHERE) {
        S.kind = 0u; S.c = pr.p0; S.nrm = float3(0, 0, 0); S.R2 = pr.p1.x * pr.p1.x; S.sgn = 1.0f;
    } else {
        S.kind = 1u; S.c = pr.p0; S.nrm = normalize(cross(pr.p1 - pr.p0, pr.p2 - pr.p0)); S.R2 = 0.0f; S.sgn = 1.0f;
    }
    return S;
}

bool K2InsideTriangle(K2Prim pr, float3 y)
{
    // Oriented edges avoid a nearly singular Gram determinant on thin
    // triangles. Opposite orientations of shared edges evaluate symmetrically.
    float3 a = pr.p0-y, b = pr.p1-y, c = pr.p2-y;
    float3 n = cross(pr.p1-pr.p0,pr.p2-pr.p0);
    float3 w = float3(dot(cross(a,b),n),dot(cross(b,c),n),dot(cross(c,a),n));
    return all(w >= 0.0f);
}

// Candidate test of one primitive and, if the curved path crosses it before tBest, its earliest root.
void K2TestPrim(uint pi, float3 x0, float3 x1, float rho, K2Step st, K2Ray ray, bool brute, inout float tBest,
                inout uint primBest, inout K2Stats stats)
{
    K2Prim pr = gPrims[pi];
    float3 dx = x1 - x0;
    if (!brute && pr.kind == K2_PRIM_SPHERE) {
        float R = pr.p1.x;
        if (K2SegPointDist(x0, dx, pr.p0) > R + rho) return;
        // segment (with its hull) completely inside the sphere: no surface crossing possible
        if (max(length(x0 - pr.p0), length(x1 - pr.p0)) + rho < R) return;
    } else if (!brute) {
        float3 lo = min(pr.p0, min(pr.p1, pr.p2)) - rho, hi = max(pr.p0, max(pr.p1, pr.p2)) + rho;
        if (!K2SegBox(x0, dx, lo, hi)) return;
        float3 nn = normalize(cross(pr.p1 - pr.p0, pr.p2 - pr.p0));
        float s0 = dot(nn, x0 - pr.p0), s1 = dot(nn, x1 - pr.p0);
        if ((s0 > rho && s1 > rho) || (s0 < -rho && s1 < -rho)) return;
    }
    stats.candidates++;
    K2Surf S = K2PrimSurf(pr);
    float forced = (pi == ray.lastPrim) ? ray.lastSide : 0.0f;
    // A coplanar neighbour can own the same contact (shared edge).
    // Only condition its initial side, leaving subsequent crossings intact.
    if (pr.kind == K2_PRIM_TRIANGLE && ray.lastPrim < cPrimCount && pi != ray.lastPrim) {
        K2Prim old = gPrims[ray.lastPrim];
        if (old.kind == K2_PRIM_TRIANGLE && old.obj == pr.obj) {
            float3 n0 = K2PrimSurf(old).nrm;
            float orient = dot(S.nrm,n0);
            if (abs(orient) > .999999f && abs(dot(x0-S.c,S.nrm)) <= 5e-7f*(1+length(x0)))
                forced = orient >= 0 ? ray.lastSide : -ray.lastSide;
        }
    }
    float start = 0.0f;
    // A quartic position can intersect the same plane four times. A missed
    // finite face at the first crossing says nothing about the later ones.
    [loop] for (uint j = 0; j < 4; ++j) {
        float t;
        if (!K2FirstRoot(S, x0, st, start, tBest, forced, t)) break;
        if (pr.kind == K2_PRIM_TRIANGLE) {
            float3 y, dy;
            K2Dense(x0, st, t, y, dy);
            if (!K2InsideTriangle(pr, y)) {
                start = t;
                forced = dot(S.nrm, dy) >= 0.0f ? 1.0f : -1.0f;
                continue;
            }
        }
        if (t < tBest) { tBest = t; primBest = pi; }
        break;
    }
}

// --------------------------------------------------------------------------------------------
// Trace one segment from ray to its first event.
K2Hit K2TraceSegment(inout K2Ray ray, inout K2Stats stats)
{
    const float M = cM, a = cA;
    K2Hit hit;
    hit.kind = K2_HIT_NONE; hit.prim = K2_NO_PRIM; hit.x = ray.x; hit.p = ray.p; hit.D = ray.D;
    hit.grad = float3(0, 0, 0);

    float3 x0 = ray.x, p0 = ray.p;
    float D0 = ray.D;
    K2Deriv k1 = K2Rhs(x0, p0, ray.n, M, a);
    K2Field f0 = K2GetField(x0, M, a);
    float rr = max(f0.r, 1.0f);
    float h = 0.05f * rr;
    const float hmin = 1e-6f;
    K2Surf horizon; horizon.kind = 2u; horizon.c = float3(0, 0, 0); horizon.R2 = 0; horizon.sgn = 1.0f;
    horizon.nrm = float3(1.0f / (cRplus * cRplus + a * a), 1.0f / (cRplus * cRplus + a * a), 1.0f / (cRplus * cRplus));
    float horizonR = sqrt(cRplus * cRplus + a * a);
    K2Surf sky; sky.kind = 0u; sky.c = float3(0, 0, 0); sky.nrm = float3(0, 0, 0);
    sky.R2 = cSkyRadius * cSkyRadius; sky.sgn = 1.0f;

    [loop] for (uint it = 0; it < cMaxSteps; ++it) {
        float hmax = ((cFlags & 16u) ? 0.025f : 0.5f) * max(K2GetField(x0, M, a).r, 1.0f);
        h = clamp(h, hmin, hmax);
        K2Step st = K2DopriStep(x0, p0, D0, k1, h, ray.n, M, a, cRtol, cAtol);
        if (!(st.err <= 1.0f) || !all(isfinite(st.x1)) || !all(isfinite(st.p1)) || !isfinite(st.D1)) {
            if (h <= hmin) { stats.unsafe++; return hit; }
            stats.rejects++;
            h *= st.err > 1.0f ? max(0.2f, 0.9f * pow(st.err, -0.2f)) : 0.2f;
            continue;
        }
        stats.steps++;

        // ---- conservative hull of the arc: |X - x0| + |X - x1| <= dT (PHYSIK.md §6)
        float L = length(st.x1 - x0);
        float dT = st.D1 - D0;
        float slack = 4e-7f * (abs(D0) + abs(st.D1)) + 2.0f * cAtol + 1e-6f * (length(x0) + length(st.x1));
        float dTu = dT + slack;
        float Ll = max(L - slack, 0.0f);
        // The polynomial tested by K2FirstRoot differs from the chord by
        // t(1-t) [rc3 + t rc4 + t(1-t) rc5]. The linear term interpolates
        // rc3 and rc3+rc4. Valid in glass and even if drift gives D<L.
        float denseRadius = .25f * (max(length(st.rc3),length(st.rc3+st.rc4)) + .25f*length(st.rc5));
        bool brute = (cFlags & 8u) != 0u;
        if (dTu < Ll) stats.unsafe++;
        float rho = denseRadius + slack + 4*cRtol*max(length(x0),length(st.x1));
        if ((cFlags & 64u) && dTu >= Ll)
            rho = .5f * sqrt((dTu - Ll) * (dTu + Ll)) + slack;

        float tBest = 2.0f;
        uint primBest = K2_NO_PRIM;
        float3 dx = st.x1 - x0;

        // horizon
        if (M > 0.0f && (brute || K2SegPointDist(x0, dx, float3(0, 0, 0)) <= horizonR + rho)) {
            float t;
            float forced = (ray.lastPrim == K2_PRIM_HORIZON) ? ray.lastSide : 0.0f;
            if (K2FirstRoot(horizon, x0, st, 0.0f, 1.0f, forced, t) && t < tBest) { tBest = t; primBest = K2_PRIM_HORIZON; }
        }
        // finite sky sphere (test scenes)
        if (cSkyRadius > 0.0f && (brute || max(length(x0), length(st.x1)) + rho >= cSkyRadius)) {
            float t;
            if (K2FirstRoot(sky, x0, st, 0.0f, tBest, 0.0f, t) && t < tBest) { tBest = t; primBest = K2_PRIM_SKY; }
        }
        // scene primitives via the BVH
        if (cNodeCount > 0u && !brute && !(cFlags & 32u)) {
            uint stack[32];
            uint sp = 0;
            stack[sp++] = 0;
            [loop] while (sp > 0) {
                K2Node nd = gNodes[stack[--sp]];
                if (!K2SegBox(x0, dx, nd.lo - rho, nd.hi + rho)) continue;
                if (nd.count > 0u) {
                    for (uint i = 0; i < nd.count; ++i)
                        K2TestPrim(nd.first + i, x0, st.x1, rho, st, ray, false, tBest, primBest, stats);
                } else if (sp < 31) {
                    stack[sp++] = nd.first + 1;
                    stack[sp++] = nd.first;
                } else {
                    stats.unsafe++;
                    brute = true;
                    break;
                }
            }
        }
        if (brute || (cFlags & 32u)) {
            [loop] for (uint pi = 0; pi < cPrimCount; ++pi)
                K2TestPrim(pi, x0, st.x1, rho, st, ray, brute, tBest, primBest, stats);
        }

        if (primBest != K2_NO_PRIM) {
            // exact state at the event: integrate from the step start, then Newton-polish on F
            K2Surf S;
            if (primBest == K2_PRIM_HORIZON) S = horizon;
            else if (primBest == K2_PRIM_SKY) S = sky;
            else S = K2PrimSurf(gPrims[primBest]);
            float lam = tBest * h;
            K2Step e = K2DopriStep(x0, p0, D0, k1, lam, ray.n, M, a, cRtol, cAtol);
            [unroll] for (int nit = 0; nit < 2; ++nit) {
                K2Deriv de = K2Rhs(e.x1, e.p1, ray.n, M, a);
                float Fe, dFe;
                if (S.kind == 0u) {
                    // Evaluate the radius and the normal in coordinates relative
                    // to the centre. Subtracting two large world positions at
                    // the very end can reverse the near-critical TIR decision.
                    precise float3 local = (x0 - S.c) + e.rc2;
                    Fe = dot(local,local) - S.R2;
                    dFe = 2.0f * dot(local,de.xdot);
                } else K2SurfEval(S, e.x1, de.xdot, Fe, dFe);
                if (abs(dFe) > 1e-20f) {
                    float dl = -Fe / dFe;
                    if (abs(dl) < 0.25f * max(lam, 1e-6f)) {
                        lam += dl;
                        e = K2DopriStep(x0, p0, D0, k1, lam, ray.n, M, a, cRtol, cAtol);
                    }
                }
            }
            hit.prim = primBest;
            hit.kind = (primBest == K2_PRIM_HORIZON) ? K2_HIT_HORIZON : (primBest == K2_PRIM_SKY ? K2_HIT_SKY : K2_HIT_PRIM);
            hit.x = e.x1; hit.p = e.p1; hit.D = e.D1;
            precise float3 offset = (x0 - S.c) + e.rc2;
            hit.grad = S.kind == 0u ? 2.0f * offset : K2SurfGrad(S, e.x1);
            ray.x = e.x1; ray.p = e.p1; ray.D = e.D1;
            return hit;
        }

        // ---- advance
        ray.lastPrim = K2_NO_PRIM; // only suppress the contact on the first step
        x0 = st.x1; p0 = st.p1; D0 = st.D1;
        k1.xdot = st.k7x; k1.pdot = st.k7p; k1.Ddot = st.k7D;
        float grow = (st.err > 0.0f) ? min(5.0f, max(0.2f, 0.9f * pow(st.err, -0.2f))) : 5.0f;
        h *= grow;

        // infinite sky: escape once far outside everything and moving outwards
        if (cSkyRadius <= 0.0f && dot(x0, x0) > cEscapeR * cEscapeR && dot(x0, k1.xdot) > 0.0f) {
            hit.kind = K2_HIT_SKY; hit.prim = K2_PRIM_SKY;
            hit.x = x0; hit.p = p0; hit.D = D0; hit.grad = k1.xdot;   // asymptotic direction ~ Xdot
            ray.x = x0; ray.p = p0; ray.D = D0;
            return hit;
        }
        if (M > 0.0f && K2HorizonF(x0, cRplus, a) < 0.0f) {   // safety net: inside without a detected crossing
            stats.unsafe++;
            // The state inside the horizon is not a valid contact on it.
            return hit;
        }
    }
    ray.x = x0; ray.p = p0; ray.D = D0;
    return hit;   // K2_HIT_NONE: step budget exhausted
}

#endif
