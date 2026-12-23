#pragma once
#include <glm/ext/matrix_float4x4.hpp>

namespace gs {

class Camera
{
public:
	Camera() = default;
	Camera(const glm::vec3& pos);
	glm::mat4 View() const;
	glm::mat4 Proj(float aspect) const;
	glm::vec3 Forward() const;
	glm::vec3 Right() const;
	void SetPosition(const glm::vec3& pos) { m_Position = pos; }
	const glm::vec3& GetPosition() const { return m_Position; }
	void SetYawPitch(float yaw, float pitch);
	float GetYaw() const { return m_Yaw; }
	float GetPitch() const { return m_Pitch; }
	void LookAt(const glm::vec3& target);
	void Move(const glm::vec3& delta) { m_Position += delta; }
	void Rotate(float deltaYaw, float deltaPitch)
	{
		m_Yaw += deltaYaw;
		m_Pitch = glm::clamp(m_Pitch + deltaPitch, -89.0f, 89.0f);
	}

private:

	glm::vec3 m_Position = glm::vec3(0.0f, 0.0f, 3.0f);
	float m_Yaw = -90.0f;
	float m_Pitch = 0.0f;
	float m_FOV = 60.0f;
	float m_NearPlane = 0.1f;
	float m_FarPlane = 1000.0f;
};

}