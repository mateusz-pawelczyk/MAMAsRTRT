#include "Common.hlsl"

// Raytracing output texture, accessed as a UAV
RWTexture2D<float4> gOutput : register(u0);
// Running sum of LINEAR radiance over all frames since the camera last moved
RWTexture2D<float4> gAccumulatedOutput : register(u1);

// Must match FrameConstantsGPU in D3D12HelloTriangle::UpdateFrameIndexConstantBuffer
cbuffer frameIndex : register(b1)
{
	float frameIndex;   // number of frames accumulated (1 on the first frame after a reset)
	uint  cameraMoved;  // != 0 -> restart accumulation
	uint  frameCount;   // monotonically increasing, used to seed the RNG
	float padding;
};

// Raytracing acceleration structure, accessed as a SRV
RaytracingAccelerationStructure SceneBVH : register(t0);

// #DXR Extra: Perspective Camera
cbuffer CameraParams : register(b0)
{
  float4x4 view;
  float4x4 projection;
  float4x4 viewI;
  float4x4 projectionI;
}

static const int   kSamplesPerPixel = 16;
static const int   kMaxDepth        = 10; // max. number of scattering events per path (as before)
static const int   kRouletteStart   = 3;  // Russian roulette from this bounce on (unbiased)

// No depth of field: the camera is a pinhole, everything is in focus. This
// is also what a human perceives: the eye refocuses on whatever it looks at,
// and a pupil of a few millimetres gives a blur far below one pixel here.

// Camera-space direction through normalized device coordinates d (in [-1, 1]^2).
float3 CameraRayDirection(float2 d)
{
	// Point on the far plane in camera space (perspective divide), then rotate
	// into world space. Camera space is left-handed: x right, y up, z forward.
	float4 target = mul(projectionI, float4(d.x, -d.y, 1, 1));
	return normalize(mul(viewI, float4(target.xyz / target.w, 0)).xyz);
}

[shader("raygeneration")] void RayGen() {
  uint2 launchIndex = DispatchRaysIndex().xy;
  uint2 dimsU = DispatchRaysDimensions().xy;
  float2 dims = float2(dimsU);

  // Unique RNG stream per pixel and per frame
  uint seed = InitSeed(launchIndex, dimsU, frameCount);

  float3 camPos = mul(viewI, float4(0, 0, 0, 1)).xyz;

  float3 color = float3(0.0f, 0.0f, 0.0f);
  for (int i = 0; i < kSamplesPerPixel; ++i)
  {
	  // Anti-aliasing: independent sub-pixel jitter in x and y
	  float2 jitter = float2(random_float(seed), random_float(seed));
	  float2 d = ((launchIndex + jitter) / dims) * 2.f - 1.f;

	  RayDesc ray;
	  ray.Origin = camPos;
	  ray.Direction = CameraRayDirection(d);
	  ray.TMin = 0;
	  ray.TMax = 100000;

	  HitInfo payload;
	  payload.seed = SplitSeed(seed); // independent stream for this path
	  seed = pcg_hash(seed);

	  // Iterative path tracing: one TraceRay per bounce, no recursion.
	  // Same result as the old recursive version (a path that is still
	  // bouncing after kMaxDepth scattering events contributes black).
	  float3 throughput = float3(1, 1, 1);
	  float3 radiance = float3(0, 0, 0);
	  for (int bounce = 0; bounce <= kMaxDepth; ++bounce)
	  {
		  TraceRay(SceneBVH, RAY_FLAG_FORCE_OPAQUE, 0xFF, 0, 0, 0, ray, payload);

		  if (payload.hitT < 0.0f) {             // miss: sky light
			  radiance = throughput * payload.color;
			  break;
		  }
		  if (bounce == kMaxDepth)               // too many bounces
			  break;

		  throughput *= payload.color;
		  float survive = max(throughput.r, max(throughput.g, throughput.b));
		  if (survive <= 0.0f)                   // absorbed
			  break;

		  // Russian roulette: kill dim paths early, boost the survivors so
		  // the estimate stays unbiased.
		  if (bounce >= kRouletteStart) {
			  survive = min(survive, 0.95f);
			  if (random_float(payload.seed) >= survive)
				  break;
			  throughput /= survive;
		  }

		  ray.Origin = payload.nextOrigin;
		  ray.Direction = payload.nextDir;
	  }

	  if (any(isnan(radiance)) || any(isinf(radiance)))
		  radiance = float3(0, 0, 0); // never let a single bad sample poison the accumulation
	  color += radiance;
  }
  color /= kSamplesPerPixel; // linear radiance estimate for this frame

  // Progressive accumulation in LINEAR space, gamma correction (gamma 2) on output
  float4 accumulated;
  if (cameraMoved == 0 && frameIndex > 1)
	  accumulated = gAccumulatedOutput[launchIndex] + float4(color, 1.f);
  else
	  accumulated = float4(color, 1.f);

  gAccumulatedOutput[launchIndex] = accumulated;
  gOutput[launchIndex] = float4(sqrt(accumulated.rgb / accumulated.w), 1.f);
}
