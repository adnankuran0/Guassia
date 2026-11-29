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