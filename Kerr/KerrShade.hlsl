// KerrShade.hlsl - turns the stored geodesic layers into an image. Runs every frame, so the
// animated hot spot is always evaluated from the current reception phase: no stale
// accumulation, no ghosting. The geodesic data itself is never modified here.
//
// Views: 0 main (luminous disk + spot, lensed stars), 1 sky grid (geodesics without disk),
//        2 frequency ratio g, 3 travel time dt. Diagnostic magenta for open rays on demand.
//
// Emission model of the main view (a stated model, not a plasma simulation):
//   emitter-frame bolometric flux F(r) = (1 - sqrt(rIn/r)) / r^3  (Newtonian thin-disk shape),
//   plus a Gaussian spot centred at r = 8 that co-rotates at Omega(8), evaluated at the
//   emission time t_em = t_obs - dt (or frozen at t_obs for comparison).
//   colour temperature T_em = T0 (F/Fmax)^(1/4); observed temperature g*T_em;
//   observed bolometric intensity I_obs = g^4 I_em (Liouville, I_nu/nu^3 invariant).

cbuffer KerrShadeCB : register(b0)
{
    uint  sWidth, sHeight, sMode, sLayers;
    float sPhase, sOmega8, sRIn, sExposure;
    uint  sFlags;          // bit0: use emission time, bit1: show open rays, bit2: colour bar
    float sFmax, sSpotAmp, sSpotWidth;
};

RWTexture2DArray<float4> gGeo : register(u0);
RWTexture2D<unorm float4> gOut : register(u1);

static const float PI = 3.14159265358979f;
// Display ranges chosen from the 0.5-99.5 % percentiles of seven test poses (a 0..0.99, i 3..89):
// g 0.08..1.48, dt 9.6..54 t_g. Values outside saturate at the ends of the colour bar.
static const float G_LOG2_RANGE = 1.5f;
static const float DT_MIN = 5.0f, DT_MAX = 65.0f;
static const float T_INNER = 6500.0f;   // colour temperature at the flux maximum (emitter frame)
static const float EXPOSURE = 0.8f;      // display exposure of the main view (scaled by +/- keys)
static const float SATURATION = 1.6f;    // display-only chroma boost of the main view (blackbody colours are pale)

float3 SrgbToLinear(float3 c) { return c <= 0.04045f ? c / 12.92f : pow((c + 0.055f) / 1.055f, 2.4f); }
float3 LinearToSrgb(float3 c) { c = saturate(c); return c <= 0.0031308f ? 12.92f * c : 1.055f * pow(c, 1.0f / 2.4f) - 0.055f; }

uint Hash(uint x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
float Hash01(uint x) { return (Hash(x) & 0xffffffu) / 16777216.0f; }

// Planckian locus (Kim et al. 2002) -> linear sRGB with luminance Y = 1
float3 Blackbody(float T)
{
    T = clamp(T, 1667.0f, 25000.0f);
    float t = 1000.0f / T, t2 = t * t, t3 = t2 * t;
    float x = (T < 4000.0f) ? (-0.2661239f * t3 - 0.2343589f * t2 + 0.8776956f * t + 0.179910f)
                            : (-3.0258469f * t3 + 2.1070379f * t2 + 0.2226347f * t + 0.240390f);
    float x2 = x * x, x3 = x2 * x;
    float y = (T < 2222.0f) ? (-1.1063814f * x3 - 1.34811020f * x2 + 2.18555832f * x - 0.20219683f)
            : (T < 4000.0f) ? (-0.9549476f * x3 - 1.37418593f * x2 + 2.09137015f * x - 0.16748867f)
                            : ( 3.0817580f * x3 - 5.87338670f * x2 + 3.75112997f * x - 0.37001483f);
    float3 XYZ = float3(x / y, 1.0f, (1.0f - x - y) / y);
    float3 rgb = float3( 3.2404542f * XYZ.x - 1.5371385f * XYZ.y - 0.4985314f * XYZ.z,
                        -0.9692660f * XYZ.x + 1.8760108f * XYZ.y + 0.0415560f * XYZ.z,
                         0.0556434f * XYZ.x - 0.2040259f * XYZ.y + 1.0572252f * XYZ.z);
    return max(rgb, 0.0f);
}

float AcesCurve(float x) { return saturate((x * (2.51f * x + 0.03f)) / (x * (2.43f * x + 0.59f) + 0.14f)); }
// Hue-preserving filmic tonemap: the curve acts on the brightest channel and the colour keeps its
// chromaticity (per-channel ACES bleaches the Doppler-coloured inner disk to white).
float3 Tonemap(float3 c)
{
    float m = max(max(c.r, c.g), c.b);
    if (m <= 1e-8f) return 0;
    float3 t = c * (AcesCurve(m) / m);
    float over = saturate(m - 4.0f) / 12.0f;          // only far above white: gentle roll-off to white
    return lerp(t, AcesCurve(m).xxx, over);
}

float3 Hsv(float h, float s, float v)
{
    float3 k = saturate(abs(frac(h + float3(0.0f, 2.0f / 3.0f, 1.0f / 3.0f)) * 6.0f - 3.0f) - 1.0f);
    return v * lerp(float3(1, 1, 1), k, s);
}

float3 SkyDir(float lon, float lat) { return float3(cos(lat) * cos(lon), cos(lat) * sin(lon), sin(lat)); }

// Lensed star field: equal-area cells in (lon, sin lat); one candidate star per cell.
float3 Stars(float lon, float lat)
{
    const float NL = 720.0f, NZ = 360.0f;
    float3 d = SkyDir(lon, lat);
    float u = (lon + PI) / (2.0f * PI) * NL, v = (sin(lat) * 0.5f + 0.5f) * NZ;
    float3 acc = 0;
    [unroll] for (int dy = -1; dy <= 1; ++dy)
    [unroll] for (int dx = -1; dx <= 1; ++dx)
    {
        int cu = (int)floor(u) + dx, cv = (int)floor(v) + dy;
        if (cv < 0 || cv >= (int)NZ) continue;
        cu = (cu % (int)NL + (int)NL) % (int)NL;
        uint h = (uint)cu * 73856093u ^ (uint)cv * 19349663u;
        if (Hash01(h) > 0.12f) continue;
        float su = (cu + Hash01(h + 1u)) / NL * 2.0f * PI - PI;
        float sz = (cv + Hash01(h + 2u)) / NZ * 2.0f - 1.0f;
        float3 sd = SkyDir(su, asin(clamp(sz, -1.0f, 1.0f)));
        float c = dot(d, sd);
        float ang2 = max(2.0f * (1.0f - c), 0.0f);
        float mag = pow(Hash01(h + 3u), 6.0f);
        float w = 0.0011f;
        acc += (0.25f + 4.0f * mag) * exp(-ang2 / (2.0f * w * w)) * Blackbody(3000.0f + 9000.0f * Hash01(h + 4u));
    }
    return acc * 0.6f;
}

float LineMask(float v, float period, float halfWidth)
{
    float d = abs(frac(v / period + 0.5f) - 0.5f) * period;
    return 1.0f - smoothstep(halfWidth * 0.5f, halfWidth, d);
}

// Unambiguously oriented celestial grid (labels by colour):
//  northern hemisphere warm, southern cool; meridians every 15 deg coloured by longitude hue;
//  lon = 0 (behind the camera) white and thick; equator yellow; polar caps orange (N) / blue (S).
//  Asymmetric markers in the primary field behind the hole (camera at lon 0, lat 90-incl):
//  red disc at (lon +160, lat -15), green disc at (lon -160, lat -15), white disc at (lon 180, lat +5).
//  With right = +e_phi the primary image of the red marker appears right of the shadow, green left;
//  their secondary images (inside the Einstein ring) are mirrored. The white marker lies inside the
//  Einstein ring of the antipode: its primary image is outside the 60 deg field, the visible one is the
//  inverted secondary image below the shadow.
float3 SkyGrid(float lon, float lat)
{
    float3 base = (lat >= 0.0f) ? float3(0.16f, 0.07f, 0.03f) : float3(0.02f, 0.07f, 0.14f);
    base *= 0.6f + 0.4f * abs(sin(lat));
    float step = PI / 12.0f, hw = 0.0045f;
    float mer = LineMask(lon, step, hw / max(cos(lat), 0.05f));
    float par = LineMask(lat, step, hw);
    float3 c = base;
    c = lerp(c, Hsv((lon + PI) / (2.0f * PI), 0.75f, 0.9f), mer * 0.9f);
    c = lerp(c, float3(0.75f, 0.75f, 0.75f), par * 0.6f);
    c = lerp(c, float3(1.0f, 0.85f, 0.2f), 1.0f - smoothstep(0.004f, 0.009f, abs(lat)));
    c = lerp(c, float3(1, 1, 1), (1.0f - smoothstep(0.006f, 0.012f, abs(lon) * cos(lat))) * (abs(lat) < 1.45f ? 1.0f : 0.0f));
    float3 d = SkyDir(lon, lat);
    const float deg = PI / 180.0f;
    if (dot(d, SkyDir( 160.0f * deg, -15.0f * deg)) > cos(0.07f)) c = float3(1.0f, 0.1f, 0.1f);
    if (dot(d, SkyDir(-160.0f * deg, -15.0f * deg)) > cos(0.07f)) c = float3(0.1f, 1.0f, 0.2f);
    if (dot(d, SkyDir( 180.0f * deg,   5.0f * deg)) > cos(0.05f)) c = float3(1.0f, 1.0f, 1.0f);
    if (lat > 1.4f) c = lerp(c, float3(1.0f, 0.55f, 0.1f), 0.6f);   // north polar cap
    if (lat < -1.4f) c = lerp(c, float3(0.2f, 0.5f, 1.0f), 0.6f);   // south polar cap
    return SrgbToLinear(c);
}

// anti-aliased line (about 1.5 px wide) where v crosses a multiple of period; vx, vy: right/lower neighbours
float IsoLine(float v, float vx, float vy, float period)
{
    float grad = length(float2(vx - v, vy - v));
    if (grad > 0.5f * period) return 0.0f;            // jump between image orders / disk edge: no line
    float d = abs(frac(v / period + 0.5f) - 0.5f) * period / max(grad, 1e-6f);
    return 1.0f - smoothstep(0.5f, 1.25f, d);
}

float3 Diverging(float t)   // t in [0,1], 0.5 neutral: red (g<1) -> white -> blue (g>1)
{
    float3 lo = float3(0.70f, 0.09f, 0.08f), mid = float3(0.97f, 0.95f, 0.90f), hi = float3(0.10f, 0.38f, 0.85f);
    return t < 0.5f ? lerp(lo, mid, t * 2.0f) : lerp(mid, hi, t * 2.0f - 1.0f);
}

float3 Sequential(float t)  // perceptually ordered dark blue -> teal -> yellow
{
    t = saturate(t);
    float3 c0 = float3(0.15f, 0.12f, 0.40f), c1 = float3(0.10f, 0.55f, 0.60f), c2 = float3(0.98f, 0.88f, 0.30f);
    return t < 0.5f ? lerp(c0, c1, t * 2.0f) : lerp(c1, c2, t * 2.0f - 1.0f);
}

// linear-light colour of one geodesic sample
float3 ShadeSample(float4 v, bool showOpen)
{
    float r = v.x;
    if (r < -1.5f) return showOpen ? float3(1.0f, 0.0f, 0.85f) : float3(0, 0, 0);
    if (r == 0.0f) return float3(0, 0, 0);
    if (r < 0.0f)
    {
        if (sMode == 1) return SkyGrid(v.y, v.z);
        if (sMode == 0) return Stars(v.y, v.z) + 0.0025f * SkyGrid(v.y, v.z);
        return SrgbToLinear(float3(0.05f, 0.06f, 0.08f));
    }
    float g = v.z, dt = v.w;
    if (sMode == 2)
    {
        float t = saturate(0.5f + 0.5f * log2(g) / G_LOG2_RANGE);   // g in [0.35, 2.83], log scale
        float3 c = Diverging(t);
        return SrgbToLinear(c);
    }
    if (sMode == 3)
    {
        float3 c = Sequential((dt - DT_MIN) / (DT_MAX - DT_MIN)); // dt in [5, 65] t_g
        return SrgbToLinear(c);
    }
    // main view: luminous disk with co-rotating spot
    float F = (1.0f - sqrt(sRIn / r)) / (r * r * r);
    float dphi = v.y - sPhase + (((sFlags & 1u) != 0u) ? sOmega8 * dt : 0.0f);
    dphi = dphi - 2.0f * PI * floor((dphi + PI) / (2.0f * PI));
    float dr = r - 8.0f, ds = 8.0f * dphi;
    F += sSpotAmp * sFmax * exp(-(dr * dr + ds * ds) / (2.0f * sSpotWidth * sSpotWidth));
    float Tem = T_INNER * pow(max(F / sFmax, 1e-6f), 0.25f);
    float3 bb = Blackbody(g * Tem);
    float Y = dot(bb, float3(0.2126f, 0.7152f, 0.0722f));
    bb = max(Y + SATURATION * (bb - Y), 0.0f);
    return EXPOSURE * sExposure * (F / sFmax) * (g * g * g * g) * bb;
}

[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= sWidth || id.y >= sHeight) return;
    bool showOpen = (sFlags & 2u) != 0u;
    float3 acc = 0;
    uint n = max(sLayers, 1u);
    for (uint l = 0; l < n; ++l)
    {
        float3 c = ShadeSample(gGeo[uint3(id.xy, l)], showOpen);
        if (sMode == 0) c = Tonemap(c);      // tonemap per sample: bright spot edges stay smooth
        acc += c;
    }
    float3 col = acc / (float)n;

    // iso-lines of the diagnostic views with a constant width in pixels: the distance to the
    // nearest level is divided by the local image-space gradient (from layer 0 and its neighbours)
    if (sMode == 2 || sMode == 3)
    {
        uint2 p = id.xy;
        float4 v0 = gGeo[uint3(p, 0)];
        float4 vx = gGeo[uint3(min(p.x + 1, sWidth - 1), p.y, 0)];
        float4 vy = gGeo[uint3(p.x, min(p.y + 1, sHeight - 1), 0)];
        if (v0.x > 0.0f && vx.x > 0.0f && vy.x > 0.0f)
        {
            if (sMode == 2)
            {
                col *= 1.0f - 0.55f * IsoLine(log2(v0.z), log2(vx.z), log2(vy.z), 1.0f);   // g = 1/2, 1, 2
                col *= 1.0f - 0.35f * IsoLine(v0.x, vx.x, vy.x, 4.0f);                     // r = 4, 8, 12
            }
            else
                col *= 1.0f - 0.5f * IsoLine(v0.w, vx.w, vy.w, 5.0f);                      // every 5 t_g
        }
    }

    // colour bar for the diagnostic views (bottom centre)
    if ((sFlags & 4u) != 0u && (sMode == 2 || sMode == 3))
    {
        float x0 = 0.25f * sWidth, x1 = 0.75f * sWidth, y0 = sHeight - 44.0f, y1 = sHeight - 24.0f;
        if (id.x >= x0 && id.x <= x1 && id.y >= y0 && id.y <= y1)
        {
            float t = (id.x - x0) / (x1 - x0);
            float3 c = (sMode == 2) ? Diverging(t) : Sequential(t);
            float lg = (2.0f * t - 1.0f) * G_LOG2_RANGE;                                       // log2 g
            if (sMode == 2 && abs(lg - round(lg)) * (x1 - x0) < 1.0f * 2.0f * G_LOG2_RANGE) c = 0;  // g = 1/2, 1, 2
            if (sMode == 3 && LineMask(DT_MIN + (DT_MAX - DT_MIN) * t, 5.0f, 0.12f) > 0.5f) c *= 0.55f;  // 5 t_g ticks
            col = SrgbToLinear(c);
        }
    }
    gOut[id.xy] = float4(LinearToSrgb(col), 1.0f);
}
