#include "Camera.h"
#include <glm/gtc/matrix_transform.hpp>

using namespace gs;

glm::vec3 Camera::Forward() const
{
	float y = glm::radians(m_Yaw);
	float p = glm::radians(m_Pitch);
	return glm::normalize(glm::vec3(
		cos(y) * cos(p),
		sin(p),
		sin(y) * cos(p)));
}

glm::vec3 Camera::Right() const
{
	return glm::normalize(glm::cross(Forward(), glm::vec3(0, 1, 0)));
}

Camera::Camera(const glm::vec3& pos)
{
	m_Position = pos;
}

glm::mat4 Camera::View() const
{
	return glm::lookAt(m_Position, m_Position + Forward(), glm::vec3(0, 1, 0));
}

glm::mat4 Camera::Proj(float aspect) const
{
	glm::mat4 proj = glm::perspective(glm::radians(m_FOV), aspect, m_NearPlane, m_FarPlane);
	proj[1][1] *= -1.0f; // vulkan y flip
	return proj;
}

void Camera::SetYawPitch(float yaw, float pitch)
{
	m_Yaw = yaw;
	m_Pitch = glm::clamp(pitch, -89.0f, 89.0f);
}

void Camera::LookAt(const glm::vec3& target)
{
	glm::vec3 diff = target - m_Position;
	float len = glm::length(diff);
	if (len < 1e-5f)
		return;
	glm::vec3 dir = diff / len;
	m_Pitch = glm::clamp(glm::degrees(std::asin(glm::clamp(dir.y, -1.0f, 1.0f))), -89.0f, 89.0f);
	m_Yaw = glm::degrees(std::atan2(dir.z, dir.x));
}