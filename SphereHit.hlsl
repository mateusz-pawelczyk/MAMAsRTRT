#include "Common.hlsl"

// #DXR Extra - Another ray type
// Raytracing acceleration structure, accessed as a SRV
RaytracingAccelerationStructure SceneBVH : register(t0, space1);

cbuffer CameraParams : register(b0, space1)
{
	float4x4 view;
	float4x4 projection;
	float4x4 viewI;
	float4x4 projectionI;
}
struct ShadowHitInfo {
	bool isHit;
};

cbuffer SceneConstantBuffer : register(b1, space1) {
	float4 lightPosition;
	float4 lightAmbientColor;
	float4 lightDiffuseColor;
	float  elapsedTime;
}

//struct Material {
//	float4 diffuseColor;
//	float4 specularColor;
//	float4 emissiveColor;
//	float emissiveness;		// how diffuse
//	float reflectivity;
//	float refractivity;
//	float refractionIndex;
//	float fuzz;				// metalness
//	float matte;			// how matte 
//	float padding[2];		// <---- adding padding for alignment
//};


struct  Material {
	float4 albedo;
	float refractionIndex;
	float fuzz;				// metalness
	float matte;			// how matte 
	float padding;			// <---- adding padding for alignment
};

StructuredBuffer<Material> g_Materials : register(t0);


float3 GetCameraPositionFromViewMatrix(float4x4 inverseViewMatrix) {
	// Extract the translation part from the inverse view matrix
	return mul(viewI, float4(0, 0, 0, 1)).xyz;
}

	
// Retrieve hit world position.
float3 HitWorldPosition()
{
	return WorldRayOrigin() + RayTCurrent() * WorldRayDirection();
}

// ---------------------------------------------------------------------------
// Sphere materials (Ray Tracing in One Weekend). Each shader computes ONE
// scattering event and hands the next ray back to the ray generation shader
// (iterative path tracing, see RayGen.hlsl).
// ---------------------------------------------------------------------------

// Legacy debug material, not used by the scene: absorbs.
[shader("closesthit")] void SphereClosestHit(inout HitInfo payload, SphereAttributes attrib) {
	SetAbsorbed(payload);
}


[shader("closesthit")]
void SphereClosestHitLambertian(inout HitInfo payload, SphereAttributes attrib)
{
	float3 hitPosition = HitWorldPosition();
	float3 N = attrib.normal;
	Material material = g_Materials[InstanceID()];

	float3 scatter_direction = N + random_unit_vector(payload.seed);
	if (near_zero(scatter_direction))   // catch degenerate scatter direction
		scatter_direction = N;

	float3 dir = normalize(scatter_direction);
	SetScatter(payload, material.albedo.rgb, OffsetRayOrigin(hitPosition, N, dir), dir);
}


[shader("closesthit")]
void SphereClosestHitMetal(inout HitInfo payload, SphereAttributes attrib)
{
	float3 hitPosition = HitWorldPosition();
	float3 D = normalize(WorldRayDirection());
	float3 N = attrib.normal;
	Material material = g_Materials[InstanceID()];

	float fuzz = min(material.fuzz, 1.0f);
	float3 scatter_direction = reflect(D, N) + fuzz * random_in_unit_sphere(payload.seed);

	// A fuzzed reflection that points into the surface is absorbed
	if (dot(scatter_direction, N) <= 0.0f) {
		SetAbsorbed(payload);
		return;
	}

	float3 dir = normalize(scatter_direction);
	SetScatter(payload, material.albedo.rgb, OffsetRayOrigin(hitPosition, N, dir), dir);
}


[shader("closesthit")]
void SphereClosestHitDielectric(inout HitInfo payload, SphereAttributes attrib)
{
	float3 hitPosition = HitWorldPosition();
	float3 D = normalize(WorldRayDirection());
	float3 N = attrib.normal;
	Material material = g_Materials[InstanceID()];

	// Entering (outside -> glass) or leaving (glass -> outside)?
	float eta = 1.0f / material.refractionIndex;
	if (dot(N, D) > 0.0f) {
		eta = material.refractionIndex;
		N = -N;
	}

	float cos_theta = min(dot(-D, N), 1.0f);
	float sin_theta = sqrt(max(0.0f, 1.0f - cos_theta * cos_theta));

	float3 dir;
	if (eta * sin_theta > 1.0f || reflectance(cos_theta, eta) > random_float(payload.seed))
		dir = reflect(D, N);        // total internal reflection / Fresnel reflection
	else
		dir = refract(D, N, eta);

	dir = normalize(dir);
	SetScatter(payload, float3(1, 1, 1), OffsetRayOrigin(hitPosition, N, dir), dir);
}
