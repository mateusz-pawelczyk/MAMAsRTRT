#pragma once

#include <DirectXMath.h>
#include <Windows.h>
#include <string>
#include <vector>

// First-person player: a physically simulated body (vertical capsule) that
// walks, sprints, crouches, slides and jumps on the ground plane and on top of
// the spheres, plus a camera with head bob, landing spring, sprint FOV kick,
// strafe tilt, impact shake and an OptiFine-style zoom.
//
// Controls
//   W A S D      move                 Mouse        look
//   Shift        sprint               Space        jump (hold = jump on landing)
//   Ctrl         crouch, slide while sprinting
//   C (hold)     zoom, mouse wheel changes the zoom while held
//   F            toggle free flight (Space up, Ctrl down, Shift fast)
//   R            respawn
//
// The path tracer only accumulates samples while the view is EXACTLY still, so
// every animated effect here settles to its rest value exactly (no endless
// exponential tails) and Update() reports whether the view changed at all.
class FPSCamera
{
public:
	struct Vec3 { float x = 0.0f, y = 0.0f, z = 0.0f; };
	struct SphereCollider { Vec3 center; float radius = 0.0f; };

	FPSCamera(Vec3 feetPosition, float yawDegrees, float pitchDegrees);

	void Preview(float x,float z,float tx,float ty,float tz);
    void AvoidHole(Vec3 center,float radius) { m_hole=center; m_holeRadius=radius; m_forceRebuild=true; }
    void SetAspectRatio(float aspectRatio);
	// Static world used for collisions: spheres and a horizontal ground
	// rectangle at height groundY.
	void SetWorld(std::vector<SphereCollider> spheres, float groundY,
	              float minX, float minZ, float maxX, float maxZ);

	void OnKeyDown(UINT8 key);
	void OnKeyUp(UINT8 key);
	void OnMouseMove(int deltaX, int deltaY); // raw counts, deltaY > 0 = mouse moved up
	void OnMouseWheel(int wheelDelta);        // WHEEL_DELTA (120) per notch
	void ReleaseAllKeys();                    // e.g. when the window loses focus

	// Advances the simulation by deltaTime seconds. Returns true if the
	// rendered view (position, orientation or field of view) changed.
	bool Update(float deltaTime);

	DirectX::XMMATRIX GetViewMatrix() const { return m_viewMatrix; }
	DirectX::XMMATRIX GetProjectionMatrix() const { return m_projectionMatrix; }
	std::string GetDebugState() const;

private:
	// Simulation
	void Simulate(float dt);
	void SimulateWalking(float dt);
	void SimulateFlying(float dt);
	void Accelerate(Vec3 wishDir, float wishSpeed, float accel, float dt);
	void AirAccelerate(Vec3 wishDir, float wishSpeed, float dt);
	void ResolvePenetrations();
	void SnapToSupport(bool wasGrounded, float dt);
	bool SupportHeight(float x, float z, float maxHeight, float& height) const;
	bool StandingBlocked() const;
	Vec3 WishDirection(bool fly) const;
	void Respawn();

	// Camera
	void UpdateCameraEffects(float dt);
	bool BuildMatrices();

	// World
	std::vector<SphereCollider> m_spheres;
	float m_groundY = 0.0f;
	float m_groundMinX = -1e30f, m_groundMinZ = -1e30f, m_groundMaxX = 1e30f, m_groundMaxZ = 1e30f;
	Vec3 m_spawn, m_hole;
    float m_holeRadius=0;
	float m_spawnYaw = 0.0f, m_spawnPitch = 0.0f;

	// Input
	bool m_keyForward = false, m_keyBack = false, m_keyLeft = false, m_keyRight = false;
	bool m_keyJump = false, m_keySprint = false, m_keyCrouch = false;
	bool m_keyZoom = false, m_keyFly = false;
	bool m_crouchPressed = false, m_respawnRequested = false;
	float m_jumpBuffer = 0.0f;   // a jump press is honored for a short while
	float m_targetYaw = 0.0f, m_targetPitch = 0.0f; // look angles from the mouse (degrees)

	// Body
	Vec3 m_position;             // feet
	Vec3 m_velocity;
	bool m_grounded = false, m_crouched = false, m_sliding = false, m_flying = false;
	bool m_sprintActive = false;
	float m_coyoteTime = 0.0f, m_slideCooldown = 0.0f;
	float m_contactImpact = 0.0f; // fastest approach speed onto walkable ground this step
	float m_pendingLanding = 0.0f;

	// Camera state
	float m_yaw = 0.0f, m_pitch = 0.0f;   // smoothed look angles (degrees)
	float m_eyeHeight = 0.0f, m_stepSmooth = 0.0f;
	float m_landOffset = 0.0f, m_landVelocity = 0.0f;
	float m_landPitch = 0.0f, m_landPitchVelocity = 0.0f;
	float m_bobPhase = 0.0f, m_bobWeight = 0.0f;
	float m_tilt = 0.0f, m_fovKick = 0.0f, m_trauma = 0.0f, m_time = 0.0f;
	float m_zoomFactor = 4.0f, m_zoomLog = 0.0f;
	float m_aspectRatio = 16.0f / 9.0f;

	// Last view handed to the renderer
	bool m_forceRebuild = true;
	Vec3 m_lastEye;
	float m_lastYaw = 0.0f, m_lastPitch = 0.0f, m_lastRoll = 0.0f, m_lastFov = 0.0f;
	DirectX::XMMATRIX m_viewMatrix;
	DirectX::XMMATRIX m_projectionMatrix;
};
