#include "Physics/FPSController.h"
#include "imgui.h"
#include <algorithm>
#include <cmath>

namespace gs::physics {

FPSController::FPSController(Camera& camera, Window& window, const VoxelGrid& voxelGrid)
    : m_Camera(camera)
    , m_Window(window)
    , m_VoxelGrid(voxelGrid)
{
}

bool FPSController::OverlapsWorld(const glm::vec3& feetPos, const glm::mat4& invModel) const
{
    if (m_VoxelGrid.IsEmpty())
        return false;

    const glm::vec3 worldHalf(
        m_Settings.playerRadius,
        m_Settings.playerHeight * 0.5f,
        m_Settings.playerRadius);
    const glm::vec3 worldCenter = feetPos + glm::vec3(0.0f, -worldHalf.y, 0.0f);

    const glm::vec3 localCenter = glm::vec3(invModel * glm::vec4(worldCenter, 1.0f));
    const glm::mat3 invLinear(invModel);
    const glm::mat3 absInv(
        glm::abs(invLinear[0]),
        glm::abs(invLinear[1]),
        glm::abs(invLinear[2]));
    const glm::vec3 localHalf = absInv * worldHalf;

    return m_VoxelGrid.OverlapsAABB(localCenter - localHalf, localCenter + localHalf);
}

float FPSController::ComputeSafetyFloorY(const glm::mat4& model) const
{
    if (!m_VoxelGrid.HasBounds())
        return m_Settings.safetyFloorMargin;

    const glm::vec3 bMin = m_VoxelGrid.GetBoundsMin();
    const glm::vec3 bMax = m_VoxelGrid.GetBoundsMax();

    float maxWorldY = std::numeric_limits<float>::lowest();
    for (int i = 0; i < 8; ++i)
    {
        const glm::vec3 corner(
            (i & 1) ? bMax.x : bMin.x,
            (i & 2) ? bMax.y : bMin.y,
            (i & 4) ? bMax.z : bMin.z);
        const glm::vec3 worldCorner = glm::vec3(model * glm::vec4(corner, 1.0f));
        maxWorldY = std::max(maxWorldY, worldCorner.y);
    }

    return maxWorldY + m_Settings.safetyFloorMargin;
}

void FPSController::Enter(const glm::mat4& model)
{
    if (m_Active)
        return;

    m_Active = true;
    m_Velocity = glm::vec3(0.0f);
    m_IsGrounded = false;

    m_FeetPos = m_Camera.GetPosition() + glm::vec3(0.0f, m_Settings.eyeHeight, 0.0f);

    const glm::mat4 invModel = glm::inverse(model);
    if (OverlapsWorld(m_FeetPos, invModel))
    {
        const float maxNudge = std::max(m_Settings.stepHeight * 2.0f, 0.8f);
        for (float dy = 0.05f; dy <= maxNudge; dy += 0.05f)
        {
            const glm::vec3 candidate = m_FeetPos - glm::vec3(0.0f, dy, 0.0f);
            if (!OverlapsWorld(candidate, invModel))
            {
                m_FeetPos = candidate;
                break;
            }
        }
    }

    m_SpawnFeetPos = m_FeetPos;
    m_HasSpawn = true;

    m_SmoothedEyeY = m_FeetPos.y - m_Settings.eyeHeight;
    m_Camera.SetPosition(glm::vec3(m_FeetPos.x, m_SmoothedEyeY, m_FeetPos.z));

    auto* handle = m_Window.GetHandle();
    glfwSetInputMode(handle, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NoMouse;
    glfwGetCursorPos(handle, &m_LastMouseX, &m_LastMouseY);
}

void FPSController::Exit()
{
    if (!m_Active)
        return;

    m_Active = false;
    m_Velocity = glm::vec3(0.0f);
    glfwSetInputMode(m_Window.GetHandle(), GLFW_CURSOR, GLFW_CURSOR_NORMAL);
    ImGui::GetIO().ConfigFlags &= ~ImGuiConfigFlags_NoMouse;
}

void FPSController::Toggle(const glm::mat4& model)
{
    if (m_Active)
        Exit();
    else
        Enter(model);
}

void FPSController::Respawn()
{
    if (!m_HasSpawn)
        return;

    m_FeetPos = m_SpawnFeetPos;
    m_Velocity = glm::vec3(0.0f);
    m_IsGrounded = false;
    m_SmoothedEyeY = m_FeetPos.y - m_Settings.eyeHeight;
    m_Camera.SetPosition(glm::vec3(m_FeetPos.x, m_SmoothedEyeY, m_FeetPos.z));
}

void FPSController::SetSpawnHere()
{
    m_SpawnFeetPos = m_Active
        ? m_FeetPos
        : (m_Camera.GetPosition() + glm::vec3(0.0f, m_Settings.eyeHeight, 0.0f));
    m_HasSpawn = true;
}

void FPSController::OnSceneLoaded(const glm::mat4& model)
{
    if (!m_VoxelGrid.HasBounds())
    {
        m_HasSpawn = false;
        return;
    }

    const float approxScale = std::max(0.001f, glm::length(glm::vec3(model[0])));
    const float localHeight = m_Settings.playerHeight / approxScale;
    const float localRadius = m_Settings.playerRadius / approxScale;
    const glm::vec3 localSpawn = m_VoxelGrid.ComputeDefaultSpawnLocal(localHeight, localRadius);

    m_SpawnFeetPos = glm::vec3(model * glm::vec4(localSpawn, 1.0f));
    m_HasSpawn = true;

    if (m_Active)
        Respawn();
}

bool FPSController::TryMoveHorizontalAxis(int axis, float delta, const glm::mat4& invModel)
{
    if (std::fabs(delta) < 1e-6f)
        return true;

    const float stepSize = 0.08f;
    const int steps = std::max(1, static_cast<int>(std::ceil(std::fabs(delta) / stepSize)));
    const float subDelta = delta / static_cast<float>(steps);

    for (int i = 0; i < steps; ++i)
    {
        glm::vec3 candidate = m_FeetPos;
        candidate[axis] += subDelta;

        if (!OverlapsWorld(candidate, invModel))
        {
            m_FeetPos = candidate;
            continue;
        }

        // Try stepping up if grounded and step height is enabled
        bool stepped = false;
        if (m_IsGrounded && m_Settings.stepHeight > 0.0f)
        {
            const float liftIncrement = 0.05f;
            for (float lift = liftIncrement; lift <= m_Settings.stepHeight + 1e-4f; lift += liftIncrement)
            {
                const float clampedLift = std::min(lift, m_Settings.stepHeight);
                glm::vec3 liftedPos = m_FeetPos;
                liftedPos.y -= clampedLift;
                if (OverlapsWorld(liftedPos, invModel))
                    break;

                glm::vec3 steppedPos = liftedPos;
                steppedPos[axis] += subDelta;
                if (!OverlapsWorld(steppedPos, invModel))
                {
                    m_FeetPos = steppedPos;
                    stepped = true;
                    break;
                }
            }
        }

        if (!stepped)
            return false;
    }

    return true;
}

void FPSController::MoveVertical(float delta, const glm::mat4& invModel)
{
    if (std::fabs(delta) < 1e-6f)
        return;

    const float stepSize = 0.08f;
    const int steps = std::max(1, static_cast<int>(std::ceil(std::fabs(delta) / stepSize)));
    const float subDelta = delta / static_cast<float>(steps);

    for (int i = 0; i < steps; ++i)
    {
        glm::vec3 candidate = m_FeetPos;
        candidate.y += subDelta;

        if (!OverlapsWorld(candidate, invModel))
        {
            m_FeetPos = candidate;
            continue;
        }

        if (subDelta > 0.0f)
        {
            // Binary refinement to land flush on top of voxel surface (+Y is down)
            float safeY = m_FeetPos.y;
            float hitY = candidate.y;
            for (int iter = 0; iter < 6; ++iter)
            {
                const float midY = 0.5f * (safeY + hitY);
                glm::vec3 midPos = m_FeetPos;
                midPos.y = midY;
                if (OverlapsWorld(midPos, invModel))
                    hitY = midY;
                else
                    safeY = midY;
            }
            m_FeetPos.y = safeY;
            m_IsGrounded = true;
            m_Velocity.y = 0.0f;
            return;
        }
        else
        {
            m_Velocity.y = 0.0f;
            return;
        }
    }
}

void FPSController::OnUpdate(float dt, const glm::mat4& model)
{
    if (!m_Active)
        return;

    dt = std::clamp(dt, 0.0001f, 0.05f);
    auto* handle = m_Window.GetHandle();

    // Mouse look
    double xpos = 0.0;
    double ypos = 0.0;
    glfwGetCursorPos(handle, &xpos, &ypos);
    const float dx = static_cast<float>(xpos - m_LastMouseX) * m_Settings.mouseSensitivity;
    const float dy = static_cast<float>(ypos - m_LastMouseY) * m_Settings.mouseSensitivity;
    m_LastMouseX = xpos;
    m_LastMouseY = ypos;
    m_Camera.Rotate(dx, dy);

    // Horizontal input on XZ plane (Y-up)
    glm::vec3 forward = m_Camera.Forward();
    forward.y = 0.0f;
    if (glm::length(forward) > 1e-4f)
        forward = glm::normalize(forward);
    else
        forward = glm::vec3(0.0f, 0.0f, -1.0f);

    const glm::vec3 right = glm::normalize(glm::cross(forward, glm::vec3(0.0f, 1.0f, 0.0f)));

    glm::vec3 wishDir(0.0f);
    if (glfwGetKey(handle, GLFW_KEY_W) == GLFW_PRESS) wishDir += forward;
    if (glfwGetKey(handle, GLFW_KEY_S) == GLFW_PRESS) wishDir -= forward;
    if (glfwGetKey(handle, GLFW_KEY_D) == GLFW_PRESS) wishDir += right;
    if (glfwGetKey(handle, GLFW_KEY_A) == GLFW_PRESS) wishDir -= right;

    const bool sprinting =
        (glfwGetKey(handle, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS) ||
        (glfwGetKey(handle, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS);
    const float moveSpeed = sprinting ? m_Settings.sprintSpeed : m_Settings.walkSpeed;

    const bool hasInput = glm::length(wishDir) > 1e-4f;
    glm::vec2 targetVelXZ(0.0f);
    if (hasInput)
    {
        wishDir = glm::normalize(wishDir);
        targetVelXZ = glm::vec2(wishDir.x, wishDir.z) * moveSpeed;
    }

    const float accelRate = m_IsGrounded ? (hasInput ? 14.0f : 12.0f) : 5.0f;
    const float velBlend = 1.0f - std::exp(-accelRate * dt);
    m_Velocity.x = glm::mix(m_Velocity.x, targetVelXZ.x, velBlend);
    m_Velocity.z = glm::mix(m_Velocity.z, targetVelXZ.y, velBlend);

    // Jump (-Y is up)
    bool jumpedThisFrame = false;
    if (m_IsGrounded && glfwGetKey(handle, GLFW_KEY_SPACE) == GLFW_PRESS)
    {
        m_Velocity.y = -m_Settings.jumpSpeed;
        m_IsGrounded = false;
        jumpedThisFrame = true;
    }

    // Gravity (+Y is down)
    m_Velocity.y = std::min(m_Velocity.y + m_Settings.gravity * dt, 40.0f);

    const glm::mat4 invModel = glm::inverse(model);

    // Axis-separated movement with step-up fallback
    if (!TryMoveHorizontalAxis(0, m_Velocity.x * dt, invModel))
        m_Velocity.x = 0.0f;
    if (!TryMoveHorizontalAxis(2, m_Velocity.z * dt, invModel))
        m_Velocity.z = 0.0f;

    const bool wasGrounded = m_IsGrounded;
    m_IsGrounded = false;
    MoveVertical(m_Velocity.y * dt, invModel);

    // Step-down / ground snap when walking down stairs or flat surfaces (+Y is down)
    if (!m_IsGrounded && wasGrounded && !jumpedThisFrame && m_Velocity.y >= 0.0f)
    {
        const float maxSnap = std::max(0.03f, m_Settings.stepHeight);
        constexpr float kProbeStep = 0.04f;
        float prevSafe = 0.0f;
        for (float d = kProbeStep; d <= maxSnap + 1e-4f; d += kProbeStep)
        {
            const float clampedD = std::min(d, maxSnap);
            const glm::vec3 probePos = m_FeetPos + glm::vec3(0.0f, clampedD, 0.0f);
            if (OverlapsWorld(probePos, invModel))
            {
                float safeY = m_FeetPos.y + prevSafe;
                float hitY = m_FeetPos.y + clampedD;
                for (int iter = 0; iter < 6; ++iter)
                {
                    const float midY = 0.5f * (safeY + hitY);
                    glm::vec3 midPos = m_FeetPos;
                    midPos.y = midY;
                    if (OverlapsWorld(midPos, invModel))
                        hitY = midY;
                    else
                        safeY = midY;
                }
                m_FeetPos.y = safeY;
                m_IsGrounded = true;
                m_Velocity.y = 0.0f;
                break;
            }
            prevSafe = clampedD;
        }
    }

    // Safety floor & respawn (+Y is down)
    const float safetyY = ComputeSafetyFloorY(model);
    if (m_Settings.enableSafetyFloor)
    {
        if (m_FeetPos.y > safetyY)
        {
            m_FeetPos.y = safetyY;
            m_Velocity.y = 0.0f;
            m_IsGrounded = true;
        }
    }
    else if (m_FeetPos.y > safetyY + m_Settings.respawnFallDistance)
    {
        Respawn();
        return;
    }

    // Smooth vertical eye position to absorb stair steps cleanly
    const float targetEyeY = m_FeetPos.y - m_Settings.eyeHeight;
    constexpr float kEyeSmoothRate = 16.0f;
    m_SmoothedEyeY = glm::mix(m_SmoothedEyeY, targetEyeY, 1.0f - std::exp(-kEyeSmoothRate * dt));
    const float maxLag = std::max(0.25f, m_Settings.stepHeight * 1.5f);
    m_SmoothedEyeY = glm::clamp(m_SmoothedEyeY, targetEyeY - maxLag, targetEyeY + maxLag);

    m_Camera.SetPosition(glm::vec3(m_FeetPos.x, m_SmoothedEyeY, m_FeetPos.z));
}

} // namespace gs::physics
