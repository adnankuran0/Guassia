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

private:
	void ScrollCallback(double xoffset, double yoffset);

	Camera& m_Camera;
	Window& m_Window;
	bool m_IsNavigating = false;
	double m_LastMouseX = 0.0;
	double m_LastMouseY = 0.0;
	float m_Speed = 3.0f;
	float m_Sensitivity = 0.1f;
};

}