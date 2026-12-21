// K2Physics.hlsli - Kerr spacetime in outgoing Cartesian Kerr-Schild coordinates (PHYSIK.md §2-4).
//
// Conventions (fixed by Kerr-Phase2/PHYSIK.md and the frozen reference cases):
//   signature (-,+,+,+), G = c = 1, M = 1 in Kerr cases (M = 0: flat control, Minkowski everywhere)
//   +Z is the spin axis, a = J/M
//   rays are traced from the eye into the PAST; the covector is p_mu = (p_T, p) with p_T = +1
//   D = T_eye - T >= 0 is the accumulated KS time delay along the ray
//   Q is the Kerr-Schild factor (not the Carter constant), A = 1 - Q
//   g^{mu nu} = eta^{mu nu} - Q L^mu L^nu, L^mu = (-1, ell)
//   medium (static, isotropic, non-dispersive index n): Gordon metric, H = 1/2 (... + (1-n^2) p_T^2 / A)
//
// FP32 except for the critical refraction discriminant. Coordinates are relative to the hole (the host shifts them before upload).

#ifndef K2_PHYSICS_HLSLI
#define K2_PHYSICS_HLSLI

struct K2Field
{
    float Q;      // Kerr-Schild factor 2 M r^3 / (r^4 + a^2 Z^2)
    float A;      // 1 - Q  (> 0 outside the stationary limit)
    float r;      // Kerr radius (not |X|)
    float3 l;     // spatial part of the null vector ell, |ell| = 1
};

struct K2Deriv
{
    float3 xdot;  // dX/dlambda
    float3 pdot;  // dp/dlambda
    float Ddot;   // dD/dlambda (>= 0)
};

// Kerr radius r(X): r^2 = 1/2 (b + sqrt(b^2 + 4 a^2 Z^2)), b = |X|^2 - a^2.
// For b < 0 the algebraically equal form 2 a^2 Z^2 / (sqrt(...) - b) avoids cancellation.
// Also returns den = sqrt(b^2 + 4 a^2 Z^2) = 2 r^2 - b, needed by the gradient.
float K2KerrRadius(float3 x, float a, out float den, out float b)
{
    b = dot(x, x) - a * a;
    float aZ = a * x.z;
    den = sqrt(b * b + 4.0f * aZ * aZ);
    float r2 = (b >= 0.0f) ? 0.5f * (b + den) : (2.0f * aZ * aZ) / max(den - b, 1e-30f);
    return sqrt(max(r2, 0.0f));
}

K2Field K2GetField(float3 x, float M, float a)
{
    K2Field f;
    if (M == 0.0f) {                       // flat control: Minkowski, no division by r at the origin
        f.Q = 0.0f; f.A = 1.0f; f.r = length(x); f.l = float3(0, 0, 0);
        return f;
    }
    float den, b;
    float r = K2KerrRadius(x, a, den, b);
    float r2 = r * r;
    float t = r2 + a * a;
    f.r = r;
    f.Q = 2.0f * M * r2 * r / (r2 * r2 + a * a * x.z * x.z);
    f.A = 1.0f - f.Q;
    f.l = float3((-r * x.x + a * x.y) / t, (-r * x.y - a * x.x) / t, -x.z / r);
    return f;
}

// Hamilton equations (PHYSIK.md §3) for constant n on the segment.
//   Xdot = p - Q P ell, Ddot = 1 - Q P + (n^2 - 1)/A,
//   pdot = 1/2 grad Q (P^2 + (n^2-1)/A^2) + Q P J_ell^T p,     P = ell.p - p_T, p_T = 1
// In vacuum (n = 1) the medium terms are dropped before any division by A.
K2Deriv K2Rhs(float3 x, float3 p, float n, float M, float a)
{
    K2Deriv d;
    if (M == 0.0f) {
        d.xdot = p;
        d.pdot = float3(0, 0, 0);
        d.Ddot = n * n;                    // 1 + (n^2 - 1) with A = 1
        return d;
    }
    float den, b;
    float r = K2KerrRadius(x, a, den, b);
    float r2 = r * r;
    float a2 = a * a;
    float t = r2 + a2;
    float Z2 = x.z * x.z;
    float S = r2 * r2 + a2 * Z2;
    float Q = 2.0f * M * r2 * r / S;
    float3 l = float3((-r * x.x + a * x.y) / t, (-r * x.y - a * x.x) / t, -x.z / r);
    float P = dot(l, p) - 1.0f;

    // grad r = (r X, r Y, (r^2 + a^2) Z / r) / (2 r^2 - b),  2 r^2 - b = den
    float3 gr = float3(r * x.x, r * x.y, t * x.z / r) / den;
    // grad Q = 2 M r^2 [ (3 a^2 Z^2 - r^4) grad r - 2 a^2 r Z e_z ] / S^2
    float3 gQ = (2.0f * M * r2 / (S * S)) * ((3.0f * a2 * Z2 - r2 * r2) * gr - float3(0, 0, 2.0f * a2 * r * x.z));
    // J_ell^T p = c grad r + ( (-r p1 - a p2)/t, (a p1 - r p2)/t, -p3/r )
    float c = (p.x * (-x.x - 2.0f * r * l.x) + p.y * (-x.y - 2.0f * r * l.y)) / t + p.z * x.z / r2;
    float3 Jtp = c * gr + float3((-r * p.x - a * p.y) / t, (a * p.x - r * p.y) / t, -p.z / r);

    d.xdot = p - Q * P * l;
    float grav = P * P;
    d.Ddot = 1.0f - Q * P;
    if (n != 1.0f) {
        float A = 1.0f - Q;
        float m = (n * n - 1.0f) / A;
        d.Ddot += m;
        grav += m / A;
    }
    d.pdot = 0.5f * grav * gQ + Q * P * Jtp;
    return d;
}

// Hamiltonian value (diagnostics / residual tests), H = 0 on a valid ray.
float K2Hamiltonian(float3 x, float3 p, float n, float M, float a)
{
    K2Field f = K2GetField(x, M, a);
    float P = dot(f.l, p) - 1.0f;
    float h = dot(p, p) - 1.0f - f.Q * P * P;
    if (n != 1.0f) h += (1.0f - n * n) / f.A;
    return 0.5f * h;
}

// Local unit direction d (static observer, symmetric triad of PHYSIK.md §4) -> spatial covector p.
//   p = n/sqrt(A) B^{-1} d - (Q/A) ell,  B^{-1} = I + (1/sqrt(A) - 1) ell ell^T
float3 K2CovectorFromLocal(float3 d, float n, K2Field f)
{
    float sA = sqrt(f.A);
    float3 Binv_d = d + (1.0f / sA - 1.0f) * dot(f.l, d) * f.l;
    return (n / sA) * Binv_d - (f.Q / f.A) * f.l;
}

// Inverse: local unit direction of the covector, d = (sqrt(A)/n) B (p + Q ell / A), B = I + (sqrt(A) - 1) ell ell^T
float3 K2LocalFromCovector(float3 p, float n, K2Field f)
{
    float sA = sqrt(f.A);
    float3 v = p + (f.Q / f.A) * f.l;
    float3 Bv = v + (sA - 1.0f) * dot(f.l, v) * f.l;
    return (sA / n) * Bv;
}

// A spatial vector m in the local orthonormal frame: B m (normals: normalize(B grad F)).
float3 K2LocalFromCoordGradient(float3 m, K2Field f)
{
    return m + (sqrt(f.A) - 1.0f) * dot(f.l, m) * f.l;
}

// Exact interface update (PHYSIK.md §4). m = grad F (any length), n1 current index, n2 index on the other side.
//   N = m / sqrt(m.m - Q (ell.m)^2),  q = g^{mu nu} p_mu N_nu = N.(p - Q P ell)
//   reflection: p' = p - 2 q N;  transmission: q' = sgn(q) sqrt(q^2 + (n2^2 - n1^2)/A),  p' = p + (q' - q) N
// Returns the unpolarised Fresnel power reflectance R (1 for total internal reflection) and
// writes both candidate covectors. tir = true if the radicand is negative.
float K2Interface(float3 p, float3 m, float n1, float n2, K2Field f, float sphereRadius, bool conserved, inout float previousRad,
                  out float3 pRefl, out float3 pTrans, out bool tir)
{
    float lm = dot(f.l, m);
    float3 N = m * rsqrt(max(dot(m, m) - f.Q * lm * lm, 1e-30f));
    float P = dot(f.l, p) - 1.0f;
    float q = dot(N, p - f.Q * P * f.l);
    pRefl = p - 2.0f * q * N;
    // No interface at an internal boundary between equal-index volumes.
    // Keep pRefl available for the ideal mirror, even at grazing incidence.
    if (n1 == n2) {
        tir = false;
        previousRad = q*q;
        pTrans = p;
        return 0.0f;
    }
    float rad = q * q + (n2 * n2 - n1 * n1) / f.A;
    [branch] if (n1 > n2 && abs(rad) < 1e-4f * n1*n1 / f.A) {
        // Recompute the sign before division. Rounding the denominator to
        // float afterwards cannot change that sign. Avoid FP64 sqrt/div.
        double3 u = (double3)m, v = (double3)p, l = (double3)f.l;
        double i = (double)n1, j = (double)n2;
        if (f.Q == 0 && sphereRadius > 0) {
            // At a sphere m=2(X-C). In flat space the tangential momentum
            // follows from the impact parameter. Using the known radius
            // removes first-order sensitivity to error along the ray.
            double3 k = double3(u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x);
            double b = (double)sphereRadius * 2.0;
            double den = b*b*(v.x*v.x+v.y*v.y+v.z*v.z);
            rad = (float)(j*j*den-i*i*(k.x*k.x+k.y*k.y+k.z*k.z))/(float)den;
        } else {
            double Q = (double)f.Q, A = 1.0-Q;
            double ldot = l.x*u.x+l.y*u.y+l.z*u.z;
            double ptilde = l.x*v.x+l.y*v.y+l.z*v.z-1.0;
            double qraw = u.x*v.x+u.y*v.y+u.z*v.z-Q*ptilde*ldot;
            double den = u.x*u.x+u.y*u.y+u.z*u.z-Q*ldot*ldot;
            rad = (float)(qraw*qraw*A+(j*j-i*i)*den)/(float)(A*den);
        }
    }
    if (conserved) rad = previousRad;
    previousRad = rad;
    tir = rad < 0.0f;
    if (tir) {
        pTrans = pRefl;
        return 1.0f;
    }
    float q2 = (q >= 0.0f) ? sqrt(rad) : -sqrt(rad);
    pTrans = p + (q2 - q) * N;
    float sA = sqrt(f.A);
    float c1 = abs(q) * sA / n1, c2 = abs(q2) * sA / n2;
    float rs = (n1 * c1 - n2 * c2) / max(n1 * c1 + n2 * c2, 1e-30f);
    float rp = (n2 * c1 - n1 * c2) / max(n2 * c1 + n1 * c2, 1e-30f);
    return 0.5f * (rs * rs + rp * rp);
}

// Horizon r = r+ as a KS ellipsoid: (X^2+Y^2)/(r+^2+a^2) + Z^2/r+^2 - 1 (PRUEFUNG.md §2).
float K2HorizonF(float3 x, float rp, float a)
{
    return (x.x * x.x + x.y * x.y) / (rp * rp + a * a) + x.z * x.z / (rp * rp) - 1.0f;
}

float3 K2HorizonGrad(float3 x, float rp, float a)
{
    return float3(2.0f * x.x / (rp * rp + a * a), 2.0f * x.y / (rp * rp + a * a), 2.0f * x.z / (rp * rp));
}

#endif
