// Ray payload.
//
// The path is traced ITERATIVELY in the ray generation shader: every hit
// shader only computes one scattering event (attenuation + next ray) and
// returns, it never calls TraceRay itself. This keeps the DXR stack at
// recursion depth 1, which is much faster than recursive tracing.
//
// Its size (44 bytes) must match SetMaxPayloadSize in CreateRaytracingPipeline.
struct HitInfo {
  float3 color;      // miss: sky radiance, hit: attenuation of this bounce (0 = absorbed)
  float  hitT;       // < 0 on miss
  float3 nextOrigin; // origin of the scattered ray
  uint   seed;       // RNG state, advanced by the hit shader
  float3 nextDir;    // normalized direction of the scattered ray
};

// Attributes output by the raytracing when hitting a surface,
// here the barycentric coordinates
struct Attributes {
  float2 bary;
};

// Attributes reported by the procedural sphere intersection shader.
// Must be the same struct in every shader of the sphere hit groups.
struct SphereAttributes {
	float3 normal; // outward surface normal (object space == world space, uniform scale)
};

// Terminate the path (miss or absorption) / continue it from a hit shader.
void SetAbsorbed(inout HitInfo payload)
{
	payload.color = float3(0, 0, 0);
	payload.hitT = RayTCurrent();
}

void SetScatter(inout HitInfo payload, float3 attenuation, float3 origin, float3 dir)
{
	payload.color = attenuation;
	payload.hitT = RayTCurrent();
	payload.nextOrigin = origin;
	payload.nextDir = dir;
}

static const float PI = 3.14159265359f;

// ---------------------------------------------------------------------------
// Random numbers
//
// PCG hash (Jarzynski & Olano, "Hash Functions for GPU Rendering", JCGT 2020).
// Every path carries its own RNG state in the payload: the ray generation
// shader seeds it from (pixel, frame), and every bounce passes the advanced
// state on to its child ray. This keeps pixels, samples, bounces and frames
// decorrelated, so accumulation over frames actually converges.
// ---------------------------------------------------------------------------
uint pcg_hash(uint v)
{
	uint state = v * 747796405u + 2891336453u;
	uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
	return (word >> 22u) ^ word;
}

// Seed that is unique per pixel and per frame.
uint InitSeed(uint2 pixel, uint2 dims, uint frame)
{
	return pcg_hash(pcg_hash(pixel.x + pixel.y * dims.x) ^ pcg_hash(frame + 0x9E3779B9u));
}

// Derive an independent stream (e.g. for a child ray).
uint SplitSeed(uint seed)
{
	return pcg_hash(seed ^ 0xA511E9B3u);
}

// Uniform float in [0, 1).
float random_float(inout uint state)
{
	state = pcg_hash(state);
	return float(state >> 8) * (1.0f / 16777216.0f);
}

float random_float(inout uint state, float low, float high)
{
	return low + (high - low) * random_float(state);
}

// Uniformly distributed direction on the unit sphere (closed form, no loop).
float3 random_unit_vector(inout uint state)
{
	float z = random_float(state) * 2.0f - 1.0f;
	float phi = random_float(state) * 2.0f * PI;
	float r = sqrt(max(0.0f, 1.0f - z * z));
	return float3(r * cos(phi), r * sin(phi), z);
}

// Uniformly distributed point inside the unit sphere.
float3 random_in_unit_sphere(inout uint state)
{
	return random_unit_vector(state) * pow(random_float(state), 1.0f / 3.0f);
}

// Uniformly distributed point inside the unit disk.
float2 random_in_unit_disk(inout uint state)
{
	float r = sqrt(random_float(state));
	float phi = random_float(state) * 2.0f * PI;
	return float2(r * cos(phi), r * sin(phi));
}

// ---------------------------------------------------------------------------
// Robust secondary-ray origin.
//
// Instead of a fixed TMin (which is a parametric distance and therefore
// depends on the length of the direction vector), the origin is pushed off
// the surface along the geometric normal, towards the side the new ray
// travels to (outside for reflection, inside for refraction). The offset
// scales with the magnitude of the hit position, i.e. with float precision,
// so it stays tiny near the origin but still escapes self-intersection far
// away from it (the scene spans roughly 100 units).
// ---------------------------------------------------------------------------
float3 OffsetRayOrigin(float3 p, float3 n, float3 dir)
{
	float3 side = dot(n, dir) >= 0.0f ? n : -n;
	float scale = max(1.0f, max(abs(p.x), max(abs(p.y), abs(p.z))));
	return p + side * (2e-5f * scale);
}

float3 refract(float3 uv, float3 n, float etai_over_etat) {
	float cos_theta = min(dot(-uv, n), 1.0);
	float3 r_out_perp = etai_over_etat * (uv + cos_theta * n);
	float3 r_out_parallel = -sqrt(abs(1.0 - dot(r_out_perp, r_out_perp))) * n;
	return r_out_perp + r_out_parallel;
}

float reflectance(float cosine, float ref_idx) {
	// Use Schlick's approximation for reflectance.
	float r0 = (1 - ref_idx) / (1 + ref_idx);
	r0 = r0 * r0;
	return r0 + (1 - r0) * pow((1 - cosine), 5);
}

bool near_zero(float3 e)  {
	// Return true if the vector is close to zero in all dimensions.
	float s = 1e-8;
	return (abs(e.x) < s) && (abs(e.y) < s) && (abs(e.z) < s);
}





















//////// Find the world - space hit position
//////float3 worldOrigin = WorldRayOrigin() + RayTCurrent() * WorldRayDirection();
//////
//////float3 lightDir = normalize(lightPosition - worldOrigin);
//////
//////// Fire a shadow ray. The direction is hard-coded here, but can be fetched
//////// from a constant-buffer
//////ray.Origin = worldOrigin;
//////ray.Direction = lightDir;
//////ray.TMin = 0.1;
//////ray.TMax = 100000;
//////
//////// Initialize the ray payload
//////ShadowHitInfo shadowPayload;
//////shadowPayload.isHit = false;
//////
//////// Trace the ray
//////TraceRay(
//////	// Acceleration structure
//////	SceneBVH,
//////	// Flags can be used to specify the behavior upon hitting a surface
//////	RAY_FLAG_NONE,
//////	// Instance inclusion mask, which can be used to mask out some geometry to
//////	// this ray by and-ing the mask with a geometry mask. The 0xFF flag then
//////	// indicates no geometry will be masked
//////	0xFF,
//////	// Depending on the type of ray, a given object can have several hit
//////	// groups attached (ie. what to do when hitting to compute regular
//////	// shading, and what to do when hitting to compute shadows). Those hit
//////	// groups are specified sequentially in the SBT, so the value below
//////	// indicates which offset (on 4 bits) to apply to the hit groups for this
//////	// ray. In this sample we only have one hit group per object, hence an
//////	// offset of 0.
//////	1,
//////	// The offsets in the SBT can be computed from the object ID, its instance
//////	// ID, but also simply by the order the objects have been pushed in the
//////	// acceleration structure. This allows the application to group shaders in
//////	// the SBT in the same order as they are added in the AS, in which case
//////	// the value below represents the stride (4 bits representing the number
//////	// of hit groups) between two consecutive objects.
//////	0,
//////	// Index of the miss shader to use in case several consecutive miss
//////	// shaders are present in the SBT. This allows to change the behavior of
//////	// the program when no geometry have been hit, for example one to return a
//////	// sky color for regular rendering, and another returning a full
//////	// visibility value for shadow rays. This sample has only one miss shader,
//////	// hence an index 0
//////	1,
//////	// Ray information to trace
//////	ray,
//////	// Payload associated to the ray, which will be used to communicate
//////	// between the hit/miss shaders and the raygen
//////	shadowPayload);