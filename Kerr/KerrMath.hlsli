// KerrMath.hlsli - semi-analytic null geodesics of the Kerr exterior (Boyer-Lindquist, G=c=M=1).
//
// Method (see Kerr/README_Kerr.md for the derivation and the validation):
//   * Mino time tau with E-normalised constants xi = L/E, eta = Q/E^2
//     (Gralla & Lupsasca 2020, arXiv:1910.12881, eqs. 6-9).
//   * r(tau) and theta(tau) are evaluated in closed form with Jacobi elliptic functions.
//     Turning points, capture/escape and the equator crossings are therefore exact; there is
//     no step size and no integration error in the geometry of the path.
//   * Camera constants, the resolvent cubic of the radial potential and the classification
//     of its roots are computed in double precision; everything else in float.
//   * phi(tau) and t(tau): polar parts in closed form (Carlson R_F, R_D, R_J); radial parts in
//     closed form for four real roots (case A, all escaping rays) and by Gauss-Legendre
//     quadrature in the Jacobi argument for one complex root pair (case B, captured rays),
//     where the Legendre reduction would need principal values on the physical path.
//
// Output convention (PRUEFUNG.md): disk (r, phi_em - phi_cam, g, t_obs - t_em),
// sky (-1, longitude, latitude, 0), shadow (0,0,0,0), numerically open (-2,0,0,0).

#ifndef KERR_MATH_HLSLI
#define KERR_MATH_HLSLI

static const float KPI = 3.14159265358979f;

// ---------------------------------------------------------------- double helpers
double DSqrt(double x)
{
    if (x <= 0.0) return 0.0;
    double y = (double)sqrt((float)x);
    y = 0.5 * (y + x / y);
    y = 0.5 * (y + x / y);
    return y;
}

// ---------------------------------------------------------------- Carlson integrals (float)
// Duplication algorithms of Carlson (1995), "Numerical computation of real or complex
// elliptic integrals", Numer. Algorithms 10. Arguments are non-negative, at most one zero;
// p > 0 for R_J.
float CarlsonRF(float x, float y, float z)
{
    float A = (x + y + z) * (1.0f / 3.0f);
    float X = 0, Y = 0, Z = 0;
    [loop] for (int n = 0; n < 16; ++n)
    {
        X = 1.0f - x / A; Y = 1.0f - y / A; Z = -X - Y;
        if (max(abs(X), max(abs(Y), abs(Z))) < 0.0025f) break;
        float sx = sqrt(x), sy = sqrt(y), sz = sqrt(z);
        float lam = sx * sy + sy * sz + sz * sx;
        x = 0.25f * (x + lam); y = 0.25f * (y + lam); z = 0.25f * (z + lam);
        A = 0.25f * (A + lam);
    }
    float E2 = X * Y - Z * Z, E3 = X * Y * Z;
    return (1.0f - E2 / 10.0f + E3 / 14.0f + E2 * E2 / 24.0f - 3.0f * E2 * E3 / 44.0f) * rsqrt(A);
}

// R_C(1, 1+e), e > -1, well conditioned for small |e|.
float CarlsonRC1(float e)
{
    if (abs(e) < 0.02f) return 1.0f + e * (-1.0f / 3.0f + e * (0.2f + e * (-1.0f / 7.0f + e / 9.0f)));
    if (e > 0.0f) { float t = sqrt(e); return atan(t) / t; }
    float t = sqrt(-e);
    return 0.5f * log((1.0f + t) / (1.0f - t)) / t;
}

float CarlsonRJ(float x, float y, float z, float p)
{
    float A = (x + y + z + 2.0f * p) * 0.2f;
    float delta = (p - x) * (p - y) * (p - z);
    float s = 0.0f, fac = 1.0f;
    float X = 0, Y = 0, Z = 0, P = 0;
    [loop] for (int n = 0; n < 16; ++n)
    {
        X = (A - x) / A; Y = (A - y) / A; Z = (A - z) / A; P = -0.5f * (X + Y + Z);
        if (max(max(abs(X), abs(Y)), max(abs(Z), abs(P))) < 0.0025f) break;
        float sx = sqrt(x), sy = sqrt(y), sz = sqrt(z), sp = sqrt(p);
        float lam = sx * sy + sx * sz + sy * sz;
        float d = (sp + sx) * (sp + sy) * (sp + sz);
        float e = delta * (fac * fac * fac) / (d * d);
        s += fac * CarlsonRC1(e) / d;
        fac *= 0.25f;
        x = 0.25f * (x + lam); y = 0.25f * (y + lam); z = 0.25f * (z + lam); p = 0.25f * (p + lam);
        A = 0.25f * (A + lam);
    }
    float E2 = X * Y + X * Z + Y * Z - 3.0f * P * P;
    float E3 = X * Y * Z + 2.0f * E2 * P + 4.0f * P * P * P;
    float E4 = (2.0f * X * Y * Z + E2 * P + 3.0f * P * P * P) * P;
    float E5 = X * Y * Z * P * P;
    float ser = 1.0f - 3.0f * E2 / 14.0f + E3 / 6.0f + 9.0f * E2 * E2 / 88.0f - 3.0f * E4 / 22.0f
              - 9.0f * E2 * E3 / 52.0f + 3.0f * E5 / 26.0f;
    return 6.0f * s + fac * ser * rsqrt(A) / A;
}

float CarlsonRD(float x, float y, float z) { return CarlsonRJ(x, y, z, z); }

// Legendre forms from algebraic arguments: s = sin(phi) (signed), c2 = cos^2, d2 = 1 - m s^2,
// p = 1 - n s^2 (all computed by the caller without cancellation).
float EllF(float s, float c2, float d2) { return s * CarlsonRF(c2, d2, 1.0f); }
// Pi(n; phi | m) - F(phi | m)
float EllPiMinusF(float s, float c2, float d2, float p, float n) { return n * s * s * s * CarlsonRJ(c2, d2, 1.0f, p) / 3.0f; }
// int_0^phi sin^2 / sqrt(1 - m sin^2)
float EllS2(float s, float c2, float d2) { return s * s * s * CarlsonRD(c2, d2, 1.0f) / 3.0f; }

// ---------------------------------------------------------------- Jacobi functions, 0 <= m < 1
// Descending AGM / Landen (Abramowitz & Stegun 16.4). mc = 1 - m is passed directly so that
// m -> 1 (near-critical rays) loses no precision.
#define AGM_N 8
struct Agm { float a[AGM_N + 1]; float c[AGM_N + 1]; float K; float mc; };

Agm MakeAgm(float mc)
{
    Agm g;
    float a = 1.0f, b = sqrt(max(mc, 0.0f));
    g.a[0] = 1.0f; g.c[0] = sqrt(max(1.0f - mc, 0.0f));
    g.mc = max(mc, 0.0f);
    [unroll] for (int n = 1; n <= AGM_N; ++n)
    {
        float c = 0.5f * (a - b);
        float an = 0.5f * (a + b);
        b = sqrt(a * b);
        a = an;
        g.a[n] = a; g.c[n] = c;
    }
    g.K = KPI / (2.0f * g.a[AGM_N]);
    return g;
}

// sn, cn, dn of u. Reduction modulo 4K keeps the phase small enough for float.
float3 JacobiSnCnDn(float u, Agm g)
{
    float P4 = 4.0f * g.K;
    u -= P4 * round(u / P4);
    float phi = exp2((float)AGM_N) * g.a[AGM_N] * u;
    [unroll] for (int n = AGM_N; n >= 1; --n)
    {
        float sp = sin(phi);
        phi = 0.5f * (phi + asin(clamp(g.c[n] * sp / g.a[n], -1.0f, 1.0f)));
    }
    float sn = sin(phi), cn = cos(phi);
    // dn^2 = 1 - m sn^2 = mc + m cn^2 (no cancellation). The AGM form cn / cos(phi1 - phi0) is
    // 0/0 near u = K and lost ~1e-4 there in float (rays ending at their polar turning point).
    float dn = sqrt(g.mc + (1.0f - g.mc) * cn * cn);
    return float3(sn, cn, dn);
}

// ---------------------------------------------------------------- per-frame camera constants
struct KerrFrame
{
    double a, sinI, cosI;      // spin, sin/cos of camera inclination
    double kL, kE0, kE1, kTh;  // L = -kL*sinI*n_x ; E = kE0 + kE1*L ; p_theta = kTh*n_y (ZAMO tetrad)
    double focal;              // pixels
    float  width, height;
    float  R;                  // camera radius
    float  rIn, rOut;          // disk edges (rIn = prograde ISCO)
    float  rPlus, rMinus;      // horizons
    bool   disk;
};

struct KerrRay
{
    float4 result;      // PRUEFUNG convention
    int    order;       // equator crossing index of the event (disk) or number of crossings (sky)
    int    status;      // 0 ok
};

// ---------------------------------------------------------------- the tracer
#define KERR_MAX_CROSSINGS 32
#define KERR_MAX_PANELS 48
static const float GL6x[6] = { -0.9324695142f, -0.6612093865f, -0.2386191861f, 0.2386191861f, 0.6612093865f, 0.9324695142f };
static const float GL6w[6] = { 0.1713244924f, 0.3607615730f, 0.4679139346f, 0.4679139346f, 0.3607615730f, 0.1713244924f };

float WrapPi(float p) { return p - 2.0f * KPI * floor((p + KPI) / (2.0f * KPI)); }

KerrRay KerrTrace(float2 pix, KerrFrame f)
{
    KerrRay kr;
    kr.result = float4(-2.0f, 0.0f, 0.0f, 0.0f);
    kr.order = 0;
    kr.status = 0;

    // ---- pixel -> local ZAMO direction (x: +e_phi, y: -e_theta, z: -e_r), double
    double nx = ((double)pix.x - 0.5 * (double)f.width) / f.focal;
    double ny = (0.5 * (double)f.height - (double)pix.y) / f.focal;
    double inz = 1.0 / DSqrt(nx * nx + ny * ny + 1.0);
    nx *= inz; ny *= inz;
    bool inward = true;          // pinhole looking radially inward with |half angle| < 90 deg

    // ---- constants of motion
    double a = f.a;
    double L = -f.kL * f.sinI * nx;
    double E = f.kE0 + f.kE1 * L;
    double xiD = L / E;
    double pthD = f.kTh * ny / E;                    // p_theta / E
    double etaD = pthD * pthD + f.cosI * f.cosI * (xiD * xiD / (f.sinI * f.sinI) - a * a);
    // xi = 0 exactly (centre column of odd-width images) turns G_phi = xi/M * Pi(...) into 0 * inf and
    // drops the +-pi azimuth jump of the pole passage; any |xi| <= 1e-7 gives the same image mod 2 pi.
    // Applied after eta, so that eta = 0 (a = 0, image centre) still takes the exact shadow branch below.
    if (abs(xiD) < 1e-7) xiD = (xiD < 0.0) ? -1e-7 : 1e-7;
    if (etaD <= 0.0)
    {
        // vortical geodesics never reach the equator and never turn outside the horizon
        kr.result = inward ? float4(0, 0, 0, 0) : float4(-2, 0, 0, 0);
        return kr;
    }

    // ---- radial potential R = r^4 + A r^2 + B r + C, factorised via the resolvent cubic
    double Ad = a * a - etaD - xiD * xiD;
    double Bd = 2.0 * (etaD + (xiD - a) * (xiD - a));
    double Cd = -a * a * etaD;
    double c1 = 2.0 * Ad, c2 = Ad * Ad - 4.0 * Cd, c3 = -Bd * Bd;
    // float estimate of the largest real root of S^3 + c1 S^2 + c2 S + c3, then Newton in double
    float fb = (float)c1, fc = (float)c2, fd = (float)c3;
    float Pp = fc - fb * fb / 3.0f;
    float Qq = 2.0f * fb * fb * fb / 27.0f - fb * fc / 3.0f + fd;
    float disc = Qq * Qq / 4.0f + Pp * Pp * Pp / 27.0f;
    float T;
    if (disc > 0.0f)
    {
        float sd = sqrt(disc);
        float u1 = -Qq / 2.0f + sd, u2 = -Qq / 2.0f - sd;
        T = sign(u1) * pow(abs(u1), 1.0f / 3.0f) + sign(u2) * pow(abs(u2), 1.0f / 3.0f);
    }
    else
    {
        float m = 2.0f * sqrt(max(-Pp / 3.0f, 0.0f));
        float arg = (m > 0.0f) ? clamp(3.0f * Qq / (Pp * m), -1.0f, 1.0f) : 0.0f;
        T = m * cos(acos(arg) / 3.0f);
    }
    double S = (double)(T - fb / 3.0f);
    S = max(S, 1e-6);
    [unroll] for (int it = 0; it < 4; ++it)
    {
        double fS = ((S + c1) * S + c2) * S + c3;
        double dS = (3.0 * S + 2.0 * c1) * S + c2;
        S -= fS / dS;
    }
    double sD = DSqrt(S);
    double pD = 0.5 * (Ad + S + Bd / sD);
    double qD = 0.5 * (Ad + S - Bd / sD);
    double d34 = 0.25 * S - pD;   // ((r4-r3)/2)^2, < 0 for a complex pair
    double d12 = 0.25 * S - qD;
    if (d12 < 0.0) { kr.status = 1; return kr; }   // not expected for eta > 0
    double sq12 = DSqrt(d12);
    float r1 = (float)(-0.5 * sD - sq12);
    float r2 = (float)(-0.5 * sD + sq12);

    float af = (float)a;
    float xi = (float)xiD, eta = (float)etaD, Ef = (float)E;
    float R = f.R;
    float rp = f.rPlus, rm = f.rMinus;

    // ---- radial parametrisation
    bool caseA = d34 >= 0.0;
    float r3 = 0, r4 = 0, r31 = 0, r41 = 0, r43 = 0, hh = 0;   // case A
    float q31 = 0, q42 = 0;                                     // r43/r31 = h - 1, r43/r42 (small near r3 ~ r4)
    float Ab = 0, Bb = 0;                                       // case B
    float m, mc, sig, Xo, Xinf, Yh = 0.0f;
    bool turns;
    Agm g;
    if (caseA)
    {
        double sq34 = DSqrt(d34);
        r3 = (float)(0.5 * sD - sq34);
        r4 = (float)(0.5 * sD + sq34);
        r43 = (float)(2.0 * sq34);
        r31 = r3 - r1; r41 = r4 - r1;
        float r32 = r3 - r2, r42 = r4 - r2, r21 = r2 - r1;
        m = r32 * r41 / (r31 * r42);
        mc = r21 * r43 / (r31 * r42);
        sig = 0.5f * sqrt(r31 * r42);
        hh = r41 / r31;
        q31 = r43 / r31;
        q42 = r43 / r42;
        g = MakeAgm(mc);
        {   // X(R)
            float s2 = r31 * (R - r4) / (r41 * (R - r3)), cc = r43 * (R - r1) / (r41 * (R - r3));
            Xo = EllF(sqrt(s2), cc, cc + mc * s2);
        }
        {   // X(inf)
            float s2 = r31 / r41, cc = r43 / r41;
            Xinf = EllF(sqrt(s2), cc, cc + mc * s2);
        }
        turns = r4 > rp;
        if (!turns)
        {
            float s2 = r31 * (rp - r4) / (r41 * (rp - r3)), cc = r43 * (rp - r1) / (r41 * (rp - r3));
            Yh = EllF(sqrt(s2), cc, cc + mc * s2);
        }
    }
    else
    {
        // r3,4 = ur +- i vi.  mc = (r21^2 - (B-A)^2) / (4AB) cancels completely in float when the pair
        // is nearly real (vi -> 0); with B - A = r21 (x1 + x2)/(A + B) it factorises into sums of
        // non-negative terms: r21 -+ (B - A) = r21 [(A -+ x2) + (B -+ x1)] / (A + B), x_k = ur - r_k,
        // and A -+ x2 = vi^2 / (A +- x2). Evaluated once per ray in double.
        double vi2 = -d34, x2 = sD - sq12, x1 = sD + sq12;
        double Ad2 = DSqrt(x2 * x2 + vi2), Bd2 = DSqrt(x1 * x1 + vi2);
        double AmX2 = (x2 >= 0.0) ? vi2 / (Ad2 + x2) : Ad2 - x2;
        double ApX2 = (x2 >= 0.0) ? Ad2 + x2 : vi2 / (Ad2 - x2);
        double BmX1 = vi2 / (Bd2 + x1), BpX1 = Bd2 + x1;          // x1 > 0
        double r21d = 2.0 * sq12, sAB = Ad2 + Bd2;
        double mcD = r21d * r21d * (AmX2 + BmX1) * (ApX2 + BpX1) / (sAB * sAB * 4.0 * Ad2 * Bd2);
        if (!(mcD > 0.0)) { kr.status = 3; return kr; }        // degenerate: report as numerically open
        Ab = (float)Ad2; Bb = (float)Bd2;
        mc = (float)mcD;
        m = (float)(1.0 - mcD);
        sig = sqrt(Ab * Bb);
        g = MakeAgm(mc);
        turns = false;
        // X(r) = F(arccos x3(r) | m), x3 = (A(r-r1) - B(r-r2)) / (A(r-r1) + B(r-r2))
        float rr[3] = { R, rp, 0.0f };
        float Xv[3];
        [unroll] for (int k = 0; k < 3; ++k)
        {
            float om, op, den;
            if (k < 2) { den = Ab * (rr[k] - r1) + Bb * (rr[k] - r2); om = 2.0f * Bb * (rr[k] - r2) / den; op = 2.0f * Ab * (rr[k] - r1) / den; }
            else       { den = Ab + Bb; om = 2.0f * Bb / den; op = 2.0f * Ab / den; }   // r = infinity
            float x3 = op - 1.0f;                     // = 1 - om
            float s2 = om * op;                       // 1 - x3^2
            float cc = x3 * x3;
            float Fv = EllF(sqrt(s2), cc, cc + mc * s2);
            Xv[k] = (x3 >= 0.0f) ? Fv : 2.0f * g.K - Fv;
        }
        Xo = Xv[0]; Yh = Xv[1]; Xinf = Xv[2];
    }

    // ---- Mino time to the end of the orbit
    float tauEnd = turns ? (Xo + Xinf) / sig : (Xo - Yh) / sig;

    // ---- polar motion (eta > 0): cos(theta) = sqrt(w+) sn(Y | mth), Y = F(psi_o) + nu*M*tau
    float qq = eta + xi * xi - af * af;
    float dq = sqrt(qq * qq + 4.0f * af * af * eta);
    float wp = (qq >= 0.0f) ? 2.0f * eta / (qq + dq) : (-qq + dq) / (2.0f * af * af);
    float ssum = eta + xi * xi + af * af;
    float oneMinusWp = max(2.0f * xi * xi / (ssum + sqrt(max(ssum * ssum - 4.0f * af * af * xi * xi, 0.0f))), 1e-30f);
    float M = sqrt(eta / wp);
    float mth = -af * af * wp * wp / eta;
    float to = (float)f.cosI;
    float sinI2 = (float)(f.sinI * f.sinI);
    float Theta0 = (float)(pthD * pthD);
    float wmt = Theta0 * sinI2 / (af * af * to * to + M * M);   // w+ - cos^2(theta_o), cancellation free
    float so = min(to * rsqrt(wp), 1.0f);
    float c2o = wmt / wp;
    float d2o = 1.0f + af * af * wp * to * to / eta;
    float nu = (pthD > 0.0) ? 1.0f : -1.0f;                      // backward: cos(theta) grows iff p_theta > 0
    float Fo = EllF(so, c2o, d2o);
    float PoMF = EllPiMinusF(so, c2o, d2o, sinI2, wp);          // 1 - w+ so^2 = sin^2(theta_o)
    float So = EllS2(so, c2o, d2o);
    float Kth = CarlsonRF(0.0f, 1.0f - mth, 1.0f);
    float PithMK = wp * CarlsonRJ(0.0f, 1.0f - mth, 1.0f, oneMinusWp) / 3.0f;
    float Sth = CarlsonRD(0.0f, 1.0f - mth, 1.0f) / 3.0f;
    float Pith = Kth + PithMK, Po = Fo + PoMF;
    float Yo = nu * Fo;
    int j0 = (Yo < 0.0f) ? 0 : 1;

    // ---- radial integral helpers -------------------------------------------------------
    float rP3 = r3 - rp, rP4 = r4 - rp, rM3 = r3 - rm, rM4 = r4 - rm;
    float BP = af * (2.0f * rp - af * xi) / (rp - rm), BM = -af * (2.0f * rm - af * xi) / (rp - rm);
    float AP = ((8.0f - 2.0f * af * xi) * rp - 4.0f * af * af) / (rp - rm);
    float AM = -((8.0f - 2.0f * af * xi) * rm - 4.0f * af * af) / (rp - rm);
    float c0 = 4.0f + af * af - af * xi;

    // ---- equator crossings in order (sky-only view: no disk, skip)
    int kMax = f.disk ? KERR_MAX_CROSSINGS : 0;
    [loop] for (int k = 0; k < kMax; ++k)
    {
        int jj = j0 + k;
        float tau = (2.0f * (float)jj * Kth - Yo) / M;
        if (!(tau < tauEnd)) break;
        float Y = Xo - sig * tau;                 // inward start: Y decreases
        float3 jac = JacobiSnCnDn(Y, g);
        float r;
        // 1 - h sn^2 = cn^2 - (r43/r31) sn^2: avoids the cancellation of h ~ 1 near r3 ~ r4
        if (caseA) r = r3 + r43 / (jac.y * jac.y - q31 * jac.x * jac.x);
        else       r = ((Bb * r2 - Ab * r1) + (Bb * r2 + Ab * r1) * jac.y) / ((Bb - Ab) + (Bb + Ab) * jac.y);
        if (!(f.disk && r >= f.rIn && r <= f.rOut)) continue;

        // ---- disk event: phi and t ------------------------------------------------------
        float Iphi, It;
        // closed form for turning case-A rays; captured rays (case B, and case A with r4 < r+,
        // where the R_J parameter of the r+ term turns negative) use Gauss-Legendre in Y
        if (caseA && turns)
        {
            // odd antiderivatives in Y of 1/(r-r+), 1/(r-r-), r, r^2; evaluated at camera and event
            float4 G0, G1;
            [unroll] for (int e = 0; e < 2; ++e)
            {
                float re = (e == 0) ? R : r;
                float Ye = (e == 0) ? Xo : Y;
                // at the event sn, cn, dn of Y are known exactly (|Y| <= K): no sqrt of a rounded
                // s^2 that can turn negative next to the radial turning point r4
                float s2 = r31 * (re - r4) / (r41 * (re - r3));
                float cc = r43 * (re - r1) / (r41 * (re - r3));
                float s = (Ye >= 0.0f) ? sqrt(max(s2, 0.0f)) : -sqrt(max(s2, 0.0f));
                float d2 = cc + mc * s2;
                if (e == 1) { s = jac.x; s2 = s * s; cc = jac.y * jac.y; d2 = jac.z * jac.z; }
                float s3 = s * s2;
                float pP = r43 * (re - rp) / (rP4 * (re - r3));
                float pM = r43 * (re - rm) / (rM4 * (re - r3));
                float ph = r43 / (re - r3);
                // int dY/(r - r_X) = Y/r_X4 - r43 h s^3 R_J(p_X)/(3 r_X4^2): the algebraically equal
                // form Y/r_X3 - r43/(r_X3 r_X4) V_N cancels catastrophically when r3 -> r+ (xi -> 2r+/a)
                float JP = Ye / rP4 - r43 * hh * s3 * CarlsonRJ(cc, d2, 1.0f, pP) / (3.0f * rP4 * rP4);
                float JM = Ye / rM4 - r43 * hh * s3 * CarlsonRJ(cc, d2, 1.0f, pM) / (3.0f * rM4 * rM4);
                float Vh = Ye + hh * s3 * CarlsonRJ(cc, d2, 1.0f, ph) / 3.0f;
                float Ee = Ye - m * s3 * CarlsonRD(cc, d2, 1.0f) / 3.0f;
                // h - 1 = q31, m - h = -h q42, 2hm + 2h - h^2 - 3m = q31 + q42 + q31^2 - q31 q42 - 2 q31^2 q42
                float coefV = q31 + q42 + q31 * q31 - q31 * q42 - 2.0f * q31 * q31 * q42;
                float Wh = (hh * Ee - hh * q42 * Ye + coefV * Vh - hh * hh * s * sqrt(cc * d2) / ph)
                           / (-2.0f * q31 * hh * q42);
                float4 Gv = float4(JP, JM,
                                   r3 * Ye + r43 * Vh,
                                   r3 * r3 * Ye + 2.0f * r3 * r43 * Vh + r43 * r43 * Wh);
                if (e == 0) G0 = Gv; else G1 = Gv;
            }
            float4 dJ = G0 - G1;                   // path runs from Xo down to Y
            Iphi = (BP * dJ.x + BM * dJ.y) / sig;
            It = (dJ.w + 2.0f * dJ.z + c0 * (Xo - Y) + AP * dJ.x + AM * dJ.y) / sig;
        }
        else
        {
            // Gauss-Legendre in Y on [Y, Xo]; panel length proportional to the distance to the
            // nearest pole (r = infinity at Xinf, r = r+ at Yh), at most a quarter period.
            float sumPhi = 0.0f, sumT = 0.0f;
            float b = Xo;
            [loop] for (int pnl = 0; pnl < KERR_MAX_PANELS && b > Y; ++pnl)
            {
                float l = min(min(Xinf - b, 0.5f * (b - Yh)), min(g.K, b - Y));
                if (pnl == KERR_MAX_PANELS - 1) l = b - Y;   // budget guard (counted below)
                float cY = b - 0.5f * l, hw = 0.5f * l;
                [unroll] for (int q = 0; q < 6; ++q)
                {
                    float3 jq = JacobiSnCnDn(cY + hw * GL6x[q], g);
                    float rq = caseA ? r3 + r43 / (jq.y * jq.y - q31 * jq.x * jq.x)
                                     : ((Bb * r2 - Ab * r1) + (Bb * r2 + Ab * r1) * jq.y) / ((Bb - Ab) + (Bb + Ab) * jq.y);
                    float Dq = rq * rq - 2.0f * rq + af * af;
                    float w = GL6w[q] * hw / Dq;
                    sumPhi += w * af * (2.0f * rq - af * xi);
                    sumT += w * (rq * rq + af * af) * (rq * rq + af * af - af * xi);
                }
                b -= l;
                if (pnl == KERR_MAX_PANELS - 1) kr.status = 2;
            }
            Iphi = sumPhi / sig;
            It = sumT / sig;
        }
        float Gphi = xi / M * (2.0f * (float)jj * Pith - nu * Po);
        float Gt = af * af * wp / M * (2.0f * (float)jj * Sth - nu * So);
        float phi = -(Iphi + Gphi);
        float dt = It + (af * xi - af * af) * tau + Gt;
        float r15 = r * sqrt(r);
        float Om = 1.0f / (r15 + af);
        float ut = (r15 + af) / sqrt(r * r * r - 3.0f * r * r + 2.0f * af * r15);
        float gg = 1.0f / (Ef * ut * (1.0f - Om * xi));
        kr.result = float4(r, WrapPi(phi), gg, dt);
        kr.order = k;
        if (kr.status != 0) kr.result = float4(-2, 0, 0, 0);
        return kr;
    }
    // ---- no disk event
    if (!turns) { kr.result = float4(0, 0, 0, 0); return kr; }

    // ---- escape: direction at infinity
    {
        float Yth = Yo + M * tauEnd;                         // nu-signed polar Jacobi argument
        float mu = -mth;
        Agm gt = MakeAgm(1.0f / (1.0f + mu));                // parameter mu/(1+mu)
        float sq = sqrt(1.0f + mu);
        float Kt = gt.K / sq;                                 // K(mth)
        float jn = round(Yth / (2.0f * Kt));
        float yr = Yth - 2.0f * jn * Kt;
        float3 jt = JacobiSnCnDn(yr * sq, gt);
        float se = jt.x / jt.z / sq;                          // sn(yr | mth)
        float ce2 = (jt.y / jt.z) * (jt.y / jt.z);
        float de2 = 1.0f / (jt.z * jt.z);
        float sgnHalf = (fmod(abs(jn), 2.0f) > 0.5f) ? -1.0f : 1.0f;
        float cth = sgnHalf * nu * sqrt(wp) * se;
        float sth2 = oneMinusWp + wp * ce2;                  // sin^2(theta) = 1 - w+ sn^2, cancellation free
        float pe = max(sth2, 1e-12f);
        float Pe = yr + EllPiMinusF(se, ce2, de2, pe, wp);    // F(am yr) = yr for |yr| <= K
        float Gphi = xi / M * (2.0f * jn * Pith + Pe - nu * Po);
        // radial part to r = infinity (case A closed form, N+- terms only)
        float4 Gc = 0, Gi = 0;
        [unroll] for (int e = 0; e < 2; ++e)
        {
            float s2, cc, pP, pM, Ye;
            if (e == 0) { s2 = r31 * (R - r4) / (r41 * (R - r3)); cc = r43 * (R - r1) / (r41 * (R - r3));
                          pP = r43 * (R - rp) / (rP4 * (R - r3)); pM = r43 * (R - rm) / (rM4 * (R - r3)); Ye = Xo; }
            else        { s2 = r31 / r41; cc = r43 / r41; pP = r43 / rP4; pM = r43 / rM4; Ye = -Xinf; }
            float s = (Ye >= 0.0f) ? sqrt(s2) : -sqrt(s2);
            float d2 = cc + mc * s2, s3 = s * s2;
            float4 Gv = float4(Ye / rP4 - r43 * hh * s3 * CarlsonRJ(cc, d2, 1.0f, pP) / (3.0f * rP4 * rP4),
                               Ye / rM4 - r43 * hh * s3 * CarlsonRJ(cc, d2, 1.0f, pM) / (3.0f * rM4 * rM4), 0, 0);
            if (e == 0) Gc = Gv; else Gi = Gv;
        }
        float4 dJ = Gc - Gi;
        float Iphi = (BP * dJ.x + BM * dJ.y) / sig;
        float phi = -(Iphi + Gphi);
        kr.result = float4(-1.0f, WrapPi(phi), atan2(cth, sqrt(sth2)), 0.0f);
        return kr;
    }
}

#endif
