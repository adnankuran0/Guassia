#include "CameraController.h"
#include "Window.h"
#include "imgui.h"

using namespace gs;
CameraController::CameraController(Camera& camera, Window& window) : m_Camera(camera), m_Window(window)
{
    window.SetScrollCallback([this](double xoffset, double yoffset) {
        ScrollCallback(xoffset, yoffset);
    });
}

void CameraController::OnUpdate(float dt)
{
    auto handle = m_Window.GetHandle();
    if (!m_IsNavigating)
    {
        ImGuiIO& io = ImGui::GetIO();
        if (io.WantCaptureMouse) return;
    }
    bool isRightClickDown = glfwGetMouseButton(handle, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS;
    if (isRightClickDown)
    {
        if (!m_IsNavigating)
        {
            m_IsNavigating = true;
            glfwSetInputMode(handle, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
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
    }
}

void CameraController::ScrollCallback(double xoffset, double yoffset)
{
    m_Speed += static_cast<float>(yoffset) * 0.5f;
    if (m_Speed < 0.1f) m_Speed = 0.1f;
}
