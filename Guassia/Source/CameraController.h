#pragma once
#include "Camera.h"
#include "Window.h"

namespace gs
{

class CameraController
{
public:
	CameraController(Camera& camera, Window& window);
	void OnUpdate(float dt, bool allowNavigation = true);

	void FocusOn(const glm::vec3& worldTarget, float desiredDistance = 0.0f);
	void AnimateTo(const glm::vec3& worldPos, float yaw, float pitch);
	void ZoomTowardTarget(float scrollDelta);
	void ClearOrbitTarget();
	void CancelNavigation();
	bool HasOrbitTarget() const { return m_HasOrbitTarget; }
	const glm::vec3& GetOrbitTarget() const { return m_OrbitTarget; }
	float GetSpeed() const { return m_Speed; }
	void SetSpeed(float speed) { m_Speed = (speed < 0.1f) ? 0.1f : speed; }
	float GetSensitivity() const { return m_Sensitivity; }
	void SetSensitivity(float sens) { m_Sensitivity = (sens < 0.01f) ? 0.01f : sens; }

private:
	void ScrollCallback(double xoffset, double yoffset);

	Camera& m_Camera;
	Window& m_Window;
	bool m_IsNavigating = false;
	bool m_IsOrbiting = false;
	double m_LastMouseX = 0.0;
	double m_LastMouseY = 0.0;
	float m_Speed = 3.0f;
	float m_Sensitivity = 0.1f;

	bool m_HasOrbitTarget = false;
	glm::vec3 m_OrbitTarget = glm::vec3(0.0f);

	bool m_FocusAnimActive = false;
	float m_FocusAnimT = 0.0f;
	glm::vec3 m_AnimStartPos = glm::vec3(0.0f);
	glm::vec3 m_AnimGoalPos = glm::vec3(0.0f);
	float m_AnimStartYaw = 0.0f;
	float m_AnimStartPitch = 0.0f;
	float m_AnimGoalYaw = 0.0f;
	float m_AnimGoalPitch = 0.0f;
};

}