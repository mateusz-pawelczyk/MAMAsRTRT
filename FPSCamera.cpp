#include "stdafx.h"
#include "FPSCamera.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

// windows.h (via stdafx.h) defines min/max macros that break std::min/std::max
#undef min
#undef max

using namespace DirectX;
using Vec3 = FPSCamera::Vec3;

namespace {

inline Vec3 operator+(Vec3 a, Vec3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
inline Vec3 operator*(Vec3 a, float s) { return { a.x * s, a.y * s, a.z * s }; }
inline float Dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float Length(Vec3 a) { return std::sqrt(Dot(a, a)); }
inline float HorizontalLength(Vec3 a) { return std::sqrt(a.x * a.x + a.z * a.z); }
inline float Clamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

const float kPi = 3.14159265358979f;
inline float Rad(float degrees) { return degrees * (kPi / 180.0f); }

// Frame-rate independent exponential approach that SNAPS to the target once
// it is close, so animations really end (needed for accumulation).
inline float Approach(float current, float target, float rate, float dt, float snap)
{
	float next = target + (current - target) * std::exp(-rate * dt);
	return std::fabs(next - target) < snap ? target : next;
}

// Damped spring towards 0 that comes to an exact rest.
inline void Spring(float& x, float& v, float stiffness, float damping, float dt)
{
	v += (-stiffness * x - damping * v) * dt;
	x += v * dt;
	if (std::fabs(x) < 1e-5f && std::fabs(v) < 1e-4f) { x = 0.0f; v = 0.0f; }
}

// Smooth pseudo-random signal in [-1, 1] for camera shake.
inline float ShakeNoise(float t)
{
	return 0.55f * std::sin(t) + 0.3f * std::sin(2.31f * t + 1.7f) + 0.15f * std::sin(4.13f * t + 0.4f);
}

namespace Tune {
	// Body. World units: the small spheres have a radius of 0.2 - 0.6.
	const float Radius = 0.22f;
	const float StandHeight = 1.0f, CrouchHeight = 0.62f;
	const float StandEye = 0.9f, CrouchEye = 0.5f;

	// Movement (Quake-style ground friction and air control)
	const float WalkSpeed = 3.2f, SprintSpeed = 6.0f, CrouchSpeed = 1.6f;
	const float GroundAccel = 12.0f;
	const float AirAccel = 8.0f, AirWishCap = 0.8f;   // allows air strafing
	const float Friction = 7.0f, StopSpeed = 1.5f;
	const float Gravity = 20.0f, JumpHeight = 0.75f;
	const float CoyoteTime = 0.10f, JumpBufferTime = 0.12f;
	const float MaxStepUp = 0.18f, GroundSnap = 0.08f, WalkableNormalY = 0.6f;
	const float Skin = 1e-5f;
	const float KillHeight = -40.0f;

	// Slide: Ctrl while sprinting
	const float SlideMinSpeed = 4.5f, SlideBoost = 2.2f, SlideMaxSpeed = 9.0f;
	const float SlideFriction = 0.9f, SlideCooldown = 0.6f;

	// Free flight (F)
	const float FlySpeed = 6.0f, FlyFastSpeed = 20.0f, FlyResponse = 10.0f;

	// Camera
	const float BaseFov = 45.0f;               // vertical, as in the original project
	const float SprintFovKick = 5.0f, SlideFovKick = 9.0f;
	const float MouseSensitivity = 0.05f;      // degrees per mouse count
	const float BobVertical = 0.028f, BobLateral = 0.016f, BobRoll = 0.35f, StepLength = 0.75f;
	const float StrafeTilt = 1.8f, SlideTilt = 2.5f;
	const float LandStiffness = 170.0f, LandDamping = 17.0f;
	const float MaxShakeAngle = 2.0f;

	// Zoom (C): quick animated zoom, cinematic mouse while zoomed
	const float DefaultZoom = 4.0f, MinZoom = 1.5f, MaxZoom = 40.0f, ZoomPerNotch = 1.18f;
	const float ZoomRate = 16.0f;              // ~0.15 s for the zoom animation
	const float CinematicLag = 0.22f;          // seconds of mouse "drag" at full zoom
}

} // namespace

//-----------------------------------------------------------------------------

FPSCamera::FPSCamera(Vec3 feetPosition, float yawDegrees, float pitchDegrees)
	: m_spawn(feetPosition), m_spawnYaw(yawDegrees), m_spawnPitch(pitchDegrees)
{
	m_zoomFactor = Tune::DefaultZoom;
	Respawn();
	BuildMatrices();
}

void FPSCamera::SetAspectRatio(float aspectRatio)
{
	m_aspectRatio = aspectRatio;
	m_forceRebuild = true;
}

void FPSCamera::SetWorld(std::vector<SphereCollider> spheres, float groundY,
                         float minX, float minZ, float maxX, float maxZ)
{
	m_spheres = std::move(spheres);
	m_groundY = groundY;
	m_groundMinX = minX; m_groundMinZ = minZ;
	m_groundMaxX = maxX; m_groundMaxZ = maxZ;
}

void FPSCamera::Preview(float x,float z,float tx,float ty,float tz)
{
    ReleaseAllKeys();
    Respawn();
    m_position={x,m_groundY,z};
    m_flying=m_respawnRequested=false;
    m_zoomLog=m_bobPhase=0;
    m_yaw=m_targetYaw=57.2957795f*atan2f(tx-x,tz-z);
    m_pitch=m_targetPitch=57.2957795f*atan2f(ty-Tune::StandEye,hypotf(tx-x,tz-z));
    m_forceRebuild=true;
    BuildMatrices();
}

void FPSCamera::Respawn()
{
	m_position = m_spawn;
	m_velocity = {};
	m_targetYaw = m_yaw = m_spawnYaw;
	m_targetPitch = m_pitch = m_spawnPitch;
	m_grounded = true;
	m_crouched = m_sliding = m_sprintActive = false;
	m_coyoteTime = m_slideCooldown = m_jumpBuffer = 0.0f;
	m_eyeHeight = Tune::StandEye;
	m_stepSmooth = m_landOffset = m_landVelocity = m_landPitch = m_landPitchVelocity = 0.0f;
	m_bobWeight = m_tilt = m_fovKick = m_trauma = 0.0f;
	m_contactImpact = m_pendingLanding = 0.0f;
}

//-----------------------------------------------------------------------------
// Input

void FPSCamera::OnKeyDown(UINT8 key)
{
	switch (key)
	{
	case 'W': m_keyForward = true; break;
	case 'S': m_keyBack = true; break;
	case 'A': m_keyLeft = true; break;
	case 'D': m_keyRight = true; break;
	case VK_SHIFT: m_keySprint = true; break;
	case VK_SPACE:
		if (!m_keyJump) m_jumpBuffer = Tune::JumpBufferTime;
		m_keyJump = true;
		break;
	case VK_CONTROL:
		if (!m_keyCrouch) m_crouchPressed = true;
		m_keyCrouch = true;
		break;
	case 'C':
		if (!m_keyZoom) m_zoomFactor = Tune::DefaultZoom; // every zoom starts at the default
		m_keyZoom = true;
		break;
	case 'F':
		if (!m_keyFly) {
			m_flying = !m_flying;
			m_grounded = false;
			m_sliding = false;
		}
		m_keyFly = true;
		break;
	case 'R': m_respawnRequested = true; break;
	}
}

void FPSCamera::OnKeyUp(UINT8 key)
{
	switch (key)
	{
	case 'W': m_keyForward = false; break;
	case 'S': m_keyBack = false; break;
	case 'A': m_keyLeft = false; break;
	case 'D': m_keyRight = false; break;
	case VK_SHIFT: m_keySprint = false; break;
	case VK_SPACE: m_keyJump = false; break;
	case VK_CONTROL: m_keyCrouch = false; break;
	case 'C': m_keyZoom = false; break;
	case 'F': m_keyFly = false; break;
	}
}

void FPSCamera::ReleaseAllKeys()
{
	m_keyForward = m_keyBack = m_keyLeft = m_keyRight = false;
	m_keyJump = m_keySprint = m_keyCrouch = m_keyZoom = m_keyFly = false;
}

void FPSCamera::OnMouseMove(int deltaX, int deltaY)
{
	// Lower sensitivity while zoomed, so aiming stays precise.
	float sensitivity = Tune::MouseSensitivity / std::exp(m_zoomLog);
	m_targetYaw += deltaX * sensitivity;
	m_targetPitch = Clamp(m_targetPitch + deltaY * sensitivity, -89.0f, 89.0f);
	// Keep the angles small without changing the smoothed difference
	if (m_targetYaw > 360.0f || m_targetYaw < -360.0f) {
		float wrap = 360.0f * std::floor(m_targetYaw / 360.0f);
		m_targetYaw -= wrap;
		m_yaw -= wrap;
		m_lastYaw -= wrap;
	}
}

void FPSCamera::OnMouseWheel(int wheelDelta)
{
	if (!m_keyZoom)
		return;
	float notches = static_cast<float>(wheelDelta) / static_cast<float>(WHEEL_DELTA);
	m_zoomFactor = Clamp(m_zoomFactor * std::pow(Tune::ZoomPerNotch, notches),
	                     Tune::MinZoom, Tune::MaxZoom);
}

//-----------------------------------------------------------------------------
// Simulation

bool FPSCamera::Update(float deltaTime)
{
	float dt = Clamp(deltaTime, 0.0f, 0.05f);
	if (m_respawnRequested) {
		m_respawnRequested = false;
		Respawn();
	}

	// Fixed-size substeps (<= 1/240 s) keep collisions stable at any frame rate.
	int steps = std::max(1, static_cast<int>(std::ceil(dt * 240.0f)));
	float h = dt / steps;
	for (int i = 0; i < steps; ++i) {
		Simulate(h);
		UpdateCameraEffects(h);
	}

	if (m_position.y < Tune::KillHeight) // fell off the world
		Respawn();

	return BuildMatrices();
}

FPSCamera::Vec3 FPSCamera::WishDirection(bool fly) const
{
	float yaw = Rad(m_yaw);
	Vec3 forward = { std::sin(yaw), 0.0f, std::cos(yaw) };
	Vec3 right = { std::cos(yaw), 0.0f, -std::sin(yaw) };
	if (fly) {
		float pitch = Rad(m_pitch);
		forward = { std::cos(pitch) * std::sin(yaw), std::sin(pitch), std::cos(pitch) * std::cos(yaw) };
	}
	float f = (m_keyForward ? 1.0f : 0.0f) - (m_keyBack ? 1.0f : 0.0f);
	float r = (m_keyRight ? 1.0f : 0.0f) - (m_keyLeft ? 1.0f : 0.0f);
	Vec3 wish = forward * f + right * r;
	if (fly)
		wish.y += (m_keyJump ? 1.0f : 0.0f) - (m_keyCrouch ? 1.0f : 0.0f);
	float len = Length(wish);
	return len > 0.0f ? wish * (1.0f / len) : Vec3{};
}

void FPSCamera::Simulate(float dt)
{
	m_jumpBuffer = std::max(0.0f, m_jumpBuffer - dt);
	m_coyoteTime = std::max(0.0f, m_coyoteTime - dt);
	m_slideCooldown = std::max(0.0f, m_slideCooldown - dt);
	m_time += dt;

	if (m_flying)
		SimulateFlying(dt);
	else
		SimulateWalking(dt);
}

void FPSCamera::SimulateFlying(float dt)
{
	m_crouchPressed = false; // no slide when switching back to walking
	Vec3 wish = WishDirection(true);
	float speed = m_keySprint ? Tune::FlyFastSpeed : Tune::FlySpeed;
	Vec3 target = wish * speed;
	float k = std::exp(-Tune::FlyResponse * dt);
	m_velocity = target + (m_velocity - target) * k;
	if (Length(wish) == 0.0f && Length(m_velocity) < 0.01f)
		m_velocity = {};
	m_position = m_position + m_velocity * dt;
	m_sprintActive = m_keySprint && Length(m_velocity) > Tune::FlySpeed + 1.0f;
	m_crouched = false;
}

void FPSCamera::Accelerate(Vec3 wishDir, float wishSpeed, float accel, float dt)
{
	float current = Dot(m_velocity, wishDir);
	float add = wishSpeed - current;
	if (add <= 0.0f)
		return;
	float gain = std::min(accel * wishSpeed * dt, add);
	m_velocity = m_velocity + wishDir * gain;
}

void FPSCamera::AirAccelerate(Vec3 wishDir, float wishSpeed, float dt)
{
	// Quake air control: the speed gain is capped per direction, the rate is
	// not. Turning smoothly while strafing in the air therefore keeps (and can
	// build up) momentum.
	float current = Dot(m_velocity, wishDir);
	float add = std::min(wishSpeed, Tune::AirWishCap) - current;
	if (add <= 0.0f)
		return;
	float gain = std::min(Tune::AirAccel * wishSpeed * dt, add);
	m_velocity = m_velocity + wishDir * gain;
}

void FPSCamera::SimulateWalking(float dt)
{
	// Crouch / stand up (only if there is room above the head)
	if (m_keyCrouch)
		m_crouched = true;
	else if (m_crouched && !StandingBlocked())
		m_crouched = false;

	float hspeed = HorizontalLength(m_velocity);

	// Slide: press Ctrl while running fast on the ground
	if (m_crouchPressed) {
		m_crouchPressed = false;
		if (m_grounded && hspeed > Tune::SlideMinSpeed && m_slideCooldown <= 0.0f) {
			float boosted = std::min(hspeed + Tune::SlideBoost, Tune::SlideMaxSpeed);
			m_velocity.x *= boosted / hspeed;
			m_velocity.z *= boosted / hspeed;
			m_sliding = true;
			m_slideCooldown = Tune::SlideCooldown;
			m_trauma = std::max(m_trauma, 0.12f);
		}
	}
	if (m_sliding && (!m_keyCrouch || (m_grounded && hspeed < Tune::CrouchSpeed + 0.3f)))
		m_sliding = false;

	Vec3 wish = WishDirection(false);
	bool hasInput = Length(wish) > 0.0f;
	bool sprinting = m_keySprint && m_keyForward && !m_crouched;
	float maxSpeed = m_crouched ? Tune::CrouchSpeed : (sprinting ? Tune::SprintSpeed : Tune::WalkSpeed);
	m_sprintActive = sprinting && hspeed > Tune::WalkSpeed + 0.5f;

	// Jump (buffered press, coyote time, holding Space jumps again on landing)
	if ((m_jumpBuffer > 0.0f || (m_keyJump && m_grounded)) && (m_grounded || m_coyoteTime > 0.0f)) {
		m_velocity.y = std::sqrt(2.0f * Tune::Gravity * Tune::JumpHeight);
		m_grounded = false;
		m_coyoteTime = 0.0f;
		m_jumpBuffer = 0.0f;
		m_landVelocity += 0.35f;     // the camera lags slightly behind the push-off
	}

	if (m_grounded) {
		// Friction
		if (hspeed > 0.0f) {
			float control = m_sliding ? hspeed : std::max(hspeed, Tune::StopSpeed);
			float friction = m_sliding ? Tune::SlideFriction : Tune::Friction;
			float newSpeed = std::max(0.0f, hspeed - control * friction * dt);
			if (newSpeed < 0.01f && !hasInput)
				newSpeed = 0.0f;     // come to a perfect rest
			m_velocity.x *= newSpeed / hspeed;
			m_velocity.z *= newSpeed / hspeed;
		}
		if (hasInput) {
			if (m_sliding)
				Accelerate(wish, Tune::CrouchSpeed, 2.0f, dt); // only a little steering
			else
				Accelerate(wish, maxSpeed, Tune::GroundAccel, dt);
		}
		m_velocity.y = 0.0f;
	}
	else {
		if (hasInput)
			AirAccelerate(wish, maxSpeed, dt);
		m_velocity.y -= Tune::Gravity * dt;
	}

	bool wasGrounded = m_grounded;
	m_position = m_position + m_velocity * dt;

	m_contactImpact = 0.0f;
	ResolvePenetrations();
	SnapToSupport(wasGrounded, dt);
}

// Push the capsule out of all spheres it overlaps and remove the velocity
// component going into them. Hard hits against steep sphere sides bounce a
// little and shake the camera.
void FPSCamera::ResolvePenetrations()
{
	const float R = Tune::Radius;
	float height = m_crouched ? Tune::CrouchHeight : Tune::StandHeight;

	for (int iteration = 0; iteration < 3; ++iteration) {
		bool any = false;
		for (const SphereCollider& s : m_spheres) {
			float reach = R + s.radius;
			float dx = m_position.x - s.center.x;
			float dz = m_position.z - s.center.z;
			if (std::fabs(dx) >= reach || std::fabs(dz) >= reach)
				continue;

			// Closest point on the capsule's vertical core segment
			float a = m_position.y + R, b = m_position.y + height - R;
			float cy = Clamp(s.center.y, a, b);
			Vec3 d = { dx, cy - s.center.y, dz };
			float dist2 = Dot(d, d);
			if (dist2 >= reach * reach)
				continue;
			float dist = std::sqrt(dist2);
			float penetration = reach - dist;
			if (penetration < Tune::Skin)
				continue;

			Vec3 n = dist > 1e-6f ? d * (1.0f / dist) : Vec3{ 0.0f, 1.0f, 0.0f };
			m_position = m_position + n * penetration;
			any = true;

			float vn = Dot(m_velocity, n);
			if (vn < 0.0f) {
				if (n.y >= Tune::WalkableNormalY) {
					m_contactImpact = std::max(m_contactImpact, -vn);
					m_velocity = m_velocity - n * vn;
				}
				else {
					float bounce = vn < -4.0f ? 0.25f : 0.0f;
					m_velocity = m_velocity - n * (vn * (1.0f + bounce));
					if (vn < -5.0f)
						m_trauma = std::min(1.0f, m_trauma + (-vn - 5.0f) * 0.08f);
				}
			}
		}
		if (!any)
			break;
	}
}

// Highest walkable surface (ground plane or sphere top) under the capsule
// center that is at most maxHeight high, as the feet height that rests on it.
bool FPSCamera::SupportHeight(float x, float z, float maxHeight, float& height) const
{
	bool found = false;
	float best = -1e30f;

	// Ground plane (not when we already fell far below it next to the edge)
	if (x >= m_groundMinX && x <= m_groundMaxX && z >= m_groundMinZ && z <= m_groundMaxZ &&
	    m_position.y > m_groundY - 0.5f && m_groundY <= maxHeight) {
		best = m_groundY;
		found = true;
	}

	const float R = Tune::Radius;
	for (const SphereCollider& s : m_spheres) {
		float reach = R + s.radius;
		float dx = x - s.center.x, dz = z - s.center.z;
		float h2 = dx * dx + dz * dz;
		if (h2 >= reach * reach)
			continue;
		float up = std::sqrt(reach * reach - h2);
		if (up / reach < Tune::WalkableNormalY) // too steep to stand on
			continue;
		float feet = s.center.y + up - R;       // bottom hemisphere touching the sphere
		if (feet <= maxHeight && feet > best) {
			best = feet;
			found = true;
		}
	}
	height = best;
	return found;
}

void FPSCamera::SnapToSupport(bool wasGrounded, float dt)
{
	float support = 0.0f;
	// While walking we may step up a little; when landing we may have sunk in
	// by up to one step of fall distance.
	float maxUp = wasGrounded ? Tune::MaxStepUp : (-m_velocity.y * dt + 0.02f);
	float maxDown = wasGrounded ? Tune::GroundSnap : 1e-4f;

	if (m_velocity.y <= 0.0f &&
	    SupportHeight(m_position.x, m_position.z, m_position.y + std::max(maxUp, 0.0f), support)) {
		float gap = m_position.y - support; // > 0: we are above the surface
		if (gap <= maxDown) {
			if (!wasGrounded) {
				m_pendingLanding = std::max(-m_velocity.y, m_contactImpact);
			}
			else if (std::fabs(gap) > 0.01f) {
				m_stepSmooth += gap; // keep the eye steady over steps, smooth it out
			}
			m_position.y = support;
			m_velocity.y = 0.0f;
			m_grounded = true;
			m_coyoteTime = Tune::CoyoteTime;
			return;
		}
	}
	m_grounded = false;
}

bool FPSCamera::StandingBlocked() const
{
	const float R = Tune::Radius;
	for (const SphereCollider& s : m_spheres) {
		float reach = R + s.radius - 0.01f;
		float dx = m_position.x - s.center.x, dz = m_position.z - s.center.z;
		if (std::fabs(dx) >= reach || std::fabs(dz) >= reach)
			continue;
		float cy = Clamp(s.center.y, m_position.y + R, m_position.y + Tune::StandHeight - R);
		float dy = cy - s.center.y;
		if (dx * dx + dy * dy + dz * dz < reach * reach)
			return true;
	}
	return false;
}

//-----------------------------------------------------------------------------
// Camera

void FPSCamera::UpdateCameraEffects(float dt)
{
	// Zoom: animate in log space, so zooming 2x -> 4x feels like 1x -> 2x
	float targetLog = m_keyZoom ? std::log(m_zoomFactor) : 0.0f;
	m_zoomLog = Approach(m_zoomLog, targetLog, Tune::ZoomRate, dt, 1e-4f);
	float zoomAmount = Clamp(m_zoomLog / std::log(2.0f), 0.0f, 1.0f);

	// Look: direct normally; while zoomed the view drags behind the mouse
	// (cinematic camera)
	float lag = Tune::CinematicLag * zoomAmount;
	if (lag > 1e-3f) {
		float k = std::exp(-dt / lag);
		m_yaw = m_targetYaw + (m_yaw - m_targetYaw) * k;
		m_pitch = m_targetPitch + (m_pitch - m_targetPitch) * k;
		if (std::fabs(m_yaw - m_targetYaw) < 1e-4f) m_yaw = m_targetYaw;
		if (std::fabs(m_pitch - m_targetPitch) < 1e-4f) m_pitch = m_targetPitch;
	}
	else {
		m_yaw = m_targetYaw;
		m_pitch = m_targetPitch;
	}

	// Eye height: crouching / sliding lowers the eye smoothly
	float eyeTarget = (!m_flying && (m_crouched || m_sliding)) ? Tune::CrouchEye : Tune::StandEye;
	m_eyeHeight = Approach(m_eyeHeight, eyeTarget, 14.0f, dt, 1e-4f);
	m_stepSmooth = Approach(m_stepSmooth, 0.0f, 14.0f, dt, 1e-4f);

	// Landing: the head dips and the view nods, proportional to the impact
	if (m_pendingLanding > 0.0f) {
		float impact = m_pendingLanding;
		m_pendingLanding = 0.0f;
		if (impact > 1.5f) {
			m_landVelocity -= std::min(impact * 0.32f, 3.5f);
			m_landPitchVelocity -= std::min(impact * 2.2f, 25.0f);
			if (impact > 9.0f)
				m_trauma = std::min(1.0f, m_trauma + (impact - 9.0f) * 0.06f);
		}
	}
	Spring(m_landOffset, m_landVelocity, Tune::LandStiffness, Tune::LandDamping, dt);
	Spring(m_landPitch, m_landPitchVelocity, Tune::LandStiffness, Tune::LandDamping, dt);

	// Head bob, driven by the distance walked
	float hspeed = HorizontalLength(m_velocity);
	bool walking = m_grounded && !m_sliding && !m_flying;
	float bobTarget = walking ? Clamp(hspeed / Tune::WalkSpeed, 0.0f, 1.5f) : 0.0f;
	m_bobWeight = Approach(m_bobWeight, bobTarget, 10.0f, dt, 1e-4f);
	if (walking)
		m_bobPhase = std::fmod(m_bobPhase + hspeed * dt * (kPi / Tune::StepLength), 2.0f * kPi);

	// Lean into strafes and slides
	float yaw = Rad(m_yaw);
	Vec3 right = { std::cos(yaw), 0.0f, -std::sin(yaw) };
	float side = Clamp(Dot(m_velocity, right) / Tune::SprintSpeed, -1.0f, 1.0f);
	float tiltTarget = m_flying ? 0.0f : side * Tune::StrafeTilt + (m_sliding ? Tune::SlideTilt : 0.0f);
	m_tilt = Approach(m_tilt, tiltTarget, 8.0f, dt, 1e-4f);

	// Field of view kick when sprinting / sliding
	float fovTarget = m_sliding ? Tune::SlideFovKick : (m_sprintActive ? Tune::SprintFovKick : 0.0f);
	m_fovKick = Approach(m_fovKick, fovTarget, 6.0f, dt, 1e-4f);

	// Impact shake fades out
	m_trauma = std::max(0.0f, m_trauma - 1.4f * dt);
	if (m_trauma < 1e-4f)
		m_trauma = 0.0f;
}

bool FPSCamera::BuildMatrices()
{
	float zoom = std::exp(m_zoomLog);
	float zoomAmount = Clamp(m_zoomLog / std::log(2.0f), 0.0f, 1.0f);

	// Head bob (much weaker while zoomed)
	float bob = m_bobWeight * (1.0f - 0.85f * zoomAmount);
	float s = std::sin(m_bobPhase);
	float bobY = (std::fabs(s) - 0.6f) * Tune::BobVertical * bob; // lowest at each footfall
	float bobX = s * Tune::BobLateral * bob;
	float bobRoll = s * Tune::BobRoll * bob;

	// Shake
	float shake = m_trauma * m_trauma * Tune::MaxShakeAngle;
	float shakeYaw = shake * ShakeNoise(m_time * 23.0f);
	float shakePitch = shake * ShakeNoise(m_time * 27.0f + 1.3f);
	float shakeRoll = shake * ShakeNoise(m_time * 19.0f + 4.1f);

	float yawDeg = m_yaw + shakeYaw;
	float pitchDeg = Clamp(m_pitch + m_landPitch + shakePitch, -89.5f, 89.5f);
	float rollDeg = m_tilt + bobRoll + shakeRoll;

	float yaw = Rad(yawDeg), pitch = Rad(pitchDeg), roll = Rad(rollDeg);
	Vec3 rightFlat = { std::cos(yaw), 0.0f, -std::sin(yaw) };
	Vec3 eye = m_position + Vec3{ 0.0f, m_eyeHeight + m_stepSmooth + m_landOffset + bobY, 0.0f } + rightFlat * bobX;

	if (m_holeRadius>0) {
        Vec3 v={eye.x-m_hole.x,eye.y-m_hole.y,eye.z-m_hole.z};
        float d=sqrtf(v.x*v.x+v.y*v.y+v.z*v.z);
        if(d<m_holeRadius) {
            if(d<1e-6f){ v={0,1,0}; d=1; }
            float k=m_holeRadius/d;
            eye={m_hole.x+k*v.x,m_hole.y+k*v.y,m_hole.z+k*v.z};
        }
    }
    float fovY = 2.0f * std::atan(std::tan(Rad(Tune::BaseFov + m_fovKick) * 0.5f) / zoom);

	bool changed = m_forceRebuild ||
		std::fabs(eye.x - m_lastEye.x) > 1e-6f || std::fabs(eye.y - m_lastEye.y) > 1e-6f ||
		std::fabs(eye.z - m_lastEye.z) > 1e-6f ||
		std::fabs(yawDeg - m_lastYaw) > 1e-5f || std::fabs(pitchDeg - m_lastPitch) > 1e-5f ||
		std::fabs(rollDeg - m_lastRoll) > 1e-5f || std::fabs(fovY - m_lastFov) > 1e-7f;
	if (!changed)
		return false;

	m_forceRebuild = false;
	m_lastEye = eye;
	m_lastYaw = yawDeg; m_lastPitch = pitchDeg; m_lastRoll = rollDeg; m_lastFov = fovY;

	// Left-handed: x right, y up, z forward (matches the ray generation shader)
	XMVECTOR forward = XMVectorSet(std::cos(pitch) * std::sin(yaw), std::sin(pitch),
	                               std::cos(pitch) * std::cos(yaw), 0.0f);
	XMVECTOR right = XMVector3Normalize(XMVector3Cross(XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f), forward));
	XMVECTOR up = XMVector3Cross(forward, right);
	XMVECTOR rolledUp = XMVectorAdd(XMVectorScale(up, std::cos(roll)), XMVectorScale(right, std::sin(roll)));

	m_viewMatrix = XMMatrixLookToLH(XMVectorSet(eye.x, eye.y, eye.z, 1.0f), forward, rolledUp);
	m_projectionMatrix = XMMatrixPerspectiveFovLH(fovY, m_aspectRatio, 0.05f, 1000.0f);
	return true;
}

std::string FPSCamera::GetDebugState() const
{
	char text[256];
	sprintf_s(text, "pos %.2f %.2f %.2f vel %.2f %.2f %.2f yaw %.1f pitch %.1f %s%s%s%s%s zoom %.2fx",
	          m_position.x, m_position.y, m_position.z,
	          m_velocity.x, m_velocity.y, m_velocity.z, m_yaw, m_pitch,
	          m_flying ? "fly " : (m_grounded ? "ground " : "air "),
	          m_crouched ? "crouch " : "", m_sliding ? "slide " : "",
	          m_sprintActive ? "sprint " : "", m_trauma > 0.0f ? "shake " : "",
	          std::exp(m_zoomLog));
	return text;
}
