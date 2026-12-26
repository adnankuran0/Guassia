#include "CameraController.h"
#include "Window.h"
#include "imgui.h"
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>

using namespace gs;
CameraController::CameraController(Camera& camera, Window& window) : m_Camera(camera), m_Window(window)
{
    window.SetScrollCallback([this](double xoffset, double yoffset) {
        ScrollCallback(xoffset, yoffset);
    });
}

void CameraController::FocusOn(const glm::vec3& worldTarget, float desiredDistance)
{
    m_OrbitTarget = worldTarget;
    m_HasOrbitTarget = true;

    glm::vec3 camPos = m_Camera.GetPosition();
    glm::vec3 toTarget = worldTarget - camPos;
    float currentDist = glm::length(toTarget);
    glm::vec3 dir = (currentDist > 1e-4f) ? (toTarget / currentDist) : m_Camera.Forward();

    float dist = desiredDistance;
    if (dist <= 0.0f)
        dist = (currentDist > 0.01f) ? std::clamp(currentDist * 0.55f, 1.0f, 6.0f) : 2.5f;

    m_AnimStartPos = camPos;
    m_AnimGoalPos = worldTarget - dir * dist;
    m_AnimStartYaw = m_Camera.GetYaw();
    m_AnimStartPitch = m_Camera.GetPitch();
    m_AnimGoalPitch = glm::clamp(glm::degrees(std::asin(glm::clamp(dir.y, -1.0f, 1.0f))), -89.0f, 89.0f);
    m_AnimGoalYaw = glm::degrees(std::atan2(dir.z, dir.x));

    float deltaYaw = std::remainder(m_AnimGoalYaw - m_AnimStartYaw, 360.0f);
    m_AnimGoalYaw = m_AnimStartYaw + deltaYaw;

    m_FocusAnimT = 0.0f;
    m_FocusAnimActive = true;
}

void CameraController::AnimateTo(const glm::vec3& worldPos, float yaw, float pitch)
{
    m_HasOrbitTarget = false;
    m_IsOrbiting = false;

    m_AnimStartPos = m_Camera.GetPosition();
    m_AnimGoalPos = worldPos;
    m_AnimStartYaw = m_Camera.GetYaw();
    m_AnimStartPitch = m_Camera.GetPitch();
    m_AnimGoalPitch = glm::clamp(pitch, -89.0f, 89.0f);
    m_AnimGoalYaw = m_AnimStartYaw + std::remainder(yaw - m_AnimStartYaw, 360.0f);

    m_FocusAnimT = 0.0f;
    m_FocusAnimActive = true;
}

void CameraController::ZoomTowardTarget(float scrollDelta)
{
    if (!m_HasOrbitTarget || std::fabs(scrollDelta) < 1e-4f)
        return;

    m_FocusAnimActive = false;

    glm::vec3 offset = m_Camera.GetPosition() - m_OrbitTarget;
    float dist = glm::length(offset);
    glm::vec3 dir = (dist > 1e-4f) ? (offset / dist) : -m_Camera.Forward();

    const float factor = std::pow(0.85f, scrollDelta);
    const float newDist = std::clamp(dist * factor, 0.15f, 200.0f);
    m_Camera.SetPosition(m_OrbitTarget + dir * newDist);
}

void CameraController::ClearOrbitTarget()
{
    m_HasOrbitTarget = false;
    m_FocusAnimActive = false;
    m_IsOrbiting = false;
}

void CameraController::CancelNavigation()
{
    if (m_IsNavigating)
    {
        m_IsNavigating = false;
        glfwSetInputMode(m_Window.GetHandle(), GLFW_CURSOR, GLFW_CURSOR_NORMAL);
        ImGui::GetIO().ConfigFlags &= ~ImGuiConfigFlags_NoMouse;
    }
    m_IsOrbiting = false;
    m_FocusAnimActive = false;
}

void CameraController::OnUpdate(float dt, bool allowNavigation)
{
    auto handle = m_Window.GetHandle();

    bool isRightClickDown = glfwGetMouseButton(handle, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS;
    bool isMiddleDown = glfwGetMouseButton(handle, GLFW_MOUSE_BUTTON_MIDDLE) == GLFW_PRESS;
    bool isAltDown = (glfwGetKey(handle, GLFW_KEY_LEFT_ALT) == GLFW_PRESS) || (glfwGetKey(handle, GLFW_KEY_RIGHT_ALT) == GLFW_PRESS);
    bool isLeftDown = glfwGetMouseButton(handle, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
    bool wantOrbit = m_HasOrbitTarget && (isMiddleDown || (isAltDown && isLeftDown));

    if (m_FocusAnimActive)
    {
        if ((isRightClickDown || wantOrbit) && allowNavigation)
        {
            m_FocusAnimActive = false;
        }
        else
        {
            constexpr float kFocusDuration = 0.35f;
            m_FocusAnimT = std::min(1.0f, m_FocusAnimT + dt / kFocusDuration);
            float inv = 1.0f - m_FocusAnimT;
            float e = 1.0f - inv * inv * inv;

            m_Camera.SetPosition(glm::mix(m_AnimStartPos, m_AnimGoalPos, e));
            m_Camera.SetYawPitch(
                glm::mix(m_AnimStartYaw, m_AnimGoalYaw, e),
                glm::mix(m_AnimStartPitch, m_AnimGoalPitch, e));

            if (m_FocusAnimT >= 1.0f)
                m_FocusAnimActive = false;
        }
    }

    if (!m_IsNavigating && !m_IsOrbiting && !allowNavigation)
    {
        return;
    }

    if (wantOrbit && !isRightClickDown)
    {
        if (!m_IsOrbiting)
        {
            m_IsOrbiting = true;
            double x, y;
            glfwGetCursorPos(handle, &x, &y);
            m_LastMouseX = x;
            m_LastMouseY = y;
        }

        double xpos, ypos;
        glfwGetCursorPos(handle, &xpos, &ypos);
        float dx = static_cast<float>(xpos - m_LastMouseX) * m_Sensitivity * 1.5f;
        float dy = static_cast<float>(ypos - m_LastMouseY) * m_Sensitivity * 1.5f;
        m_LastMouseX = xpos;
        m_LastMouseY = ypos;

        float orbitDist = glm::length(m_Camera.GetPosition() - m_OrbitTarget);
        if (orbitDist < 0.05f)
            orbitDist = 0.05f;

        m_Camera.Rotate(dx, -dy);
        m_Camera.SetPosition(m_OrbitTarget - m_Camera.Forward() * orbitDist);
        return;
    }
    else if (m_IsOrbiting)
    {
        m_IsOrbiting = false;
    }

    if (isRightClickDown)
    {
        if (!m_IsNavigating)
        {
            m_IsNavigating = true;
            glfwSetInputMode(handle, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
            ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NoMouse;
            double x, y;
            glfwGetCursorPos(handle, &x, &y);
            m_LastMouseX = x;
            m_LastMouseY = y;
        }

        double xpos, ypos;
        glfwGetCursorPos(handle, &xpos, &ypos);
        float dx = static_cast<float>(xpos - m_LastMouseX) * m_Sensitivity;
        float dy = static_cast<float>(ypos - m_LastMouseY) * m_Sensitivity;
        m_LastMouseX = xpos;
        m_LastMouseY = ypos;
        m_Camera.Rotate(dx, dy);

        glm::vec3 moveDir(0.0f);
        if (glfwGetKey(handle, GLFW_KEY_W) == GLFW_PRESS) moveDir += m_Camera.Forward();
        if (glfwGetKey(handle, GLFW_KEY_S) == GLFW_PRESS) moveDir -= m_Camera.Forward();
        if (glfwGetKey(handle, GLFW_KEY_D) == GLFW_PRESS) moveDir += m_Camera.Right();
        if (glfwGetKey(handle, GLFW_KEY_A) == GLFW_PRESS) moveDir -= m_Camera.Right();
        if (glfwGetKey(handle, GLFW_KEY_E) == GLFW_PRESS) moveDir -= glm::vec3(0, 1, 0);
        if (glfwGetKey(handle, GLFW_KEY_Q) == GLFW_PRESS) moveDir += glm::vec3(0, 1, 0);

        bool isSprinting = glfwGetKey(handle, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS;
        float speed = isSprinting ? m_Speed * 2.0f : m_Speed;

        if (glm::length(moveDir) > 0.0f)
            m_Camera.Move(glm::normalize(moveDir) * speed * dt);
    }
    else if (m_IsNavigating)
    {
        m_IsNavigating = false;
        glfwSetInputMode(handle, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
        ImGui::GetIO().ConfigFlags &= ~ImGuiConfigFlags_NoMouse;
    }
}

void CameraController::ScrollCallback(double xoffset, double yoffset)
{
    if (!m_IsNavigating)
        return;
    m_Speed += static_cast<float>(yoffset) * 0.5f;
    if (m_Speed < 0.1f) m_Speed = 0.1f;
}
