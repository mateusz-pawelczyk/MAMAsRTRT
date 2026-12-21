#include "Common.hlsl"

// Procedural unit sphere (radius 1 around the origin in object space). The
// per-instance transform (b0, from the hit group's local root signature)
// scales and places it. The UV computation (atan2/acos per hit) was removed:
// no shader used it.
cbuffer Transform : register(b0) {
	float4x4 transform;
	float4x4 invTransform;
}

[shader("intersection")] void SphereIntersection()
{
	float3 o = mul(invTransform, float4(WorldRayOrigin(), 1.0f)).xyz;
	float3 d = mul(invTransform, float4(WorldRayDirection(), 0.0f)).xyz;

	float a = dot(d, d);
	float half_b = dot(o, d);
	float c = dot(o, o) - 1.0f;
	float discriminant = half_b * half_b - a * c;

	if (discriminant > 0.0f) {
		float sqrtd = sqrt(discriminant);
		float invA = 1.0f / a;
		float tNear = (-half_b - sqrtd) * invA; // entry point
		float tFar  = (-half_b + sqrtd) * invA; // exit point

		// Take the nearest root in front of the ray. If the ray starts INSIDE
		// the sphere (e.g. a ray refracted into a glass sphere), the near root
		// is behind the origin and the exit point must be reported instead;
		// otherwise refracted rays would never leave the sphere through its
		// back face.
		float t = (tNear >= RayTMin()) ? tNear : tFar;

		if (t >= RayTMin() && t <= RayTCurrent()) {
			SphereAttributes attr;
			attr.normal = normalize(o + t * d); // outward normal; object == world direction (uniform scale)
			ReportHit(t, 0, attr);
		}
	}
}
