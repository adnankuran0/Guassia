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
private:

	glm::vec3 m_Position = glm::vec3(0.0f, 0.0f, 3.0f);
	float m_Yaw = -90.0f;
	float m_Pitch = 0.0f;
	float m_FOV = 60.0f;
	float m_NearPlane = 0.1f;
	float m_FarPlane = 100.0f;
};

}