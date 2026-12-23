#pragma once
#include "Camera.h"
#include "Window.h"
#include "Physics/VoxelGrid.h"
#include "glm/glm.hpp"

namespace gs::physics {

struct FPSPhysicsSettings
{
    float walkSpeed = 3.5f;
    float sprintSpeed = 7.0f;
    float gravity = 18.0f;
    float jumpSpeed = 6.5f;
    float playerHeight = 1.75f;
    float eyeHeight = 1.60f;
    float playerRadius = 0.20f;
    float stepHeight = 0.30f;
    float mouseSensitivity = 0.12f;
    bool enableSafetyFloor = true;
    float safetyFloorMargin = 0.0f;
    float respawnFallDistance = 15.0f;
    bool showVoxelDebug = false;
    float debugDrawRadius = 10.0f;
    int debugMaxVoxels = 1200;
};

class FPSController
{
public:
    FPSController(Camera& camera, Window& window, const VoxelGrid& voxelGrid);

    void Enter(const glm::mat4& model);
    void Exit();
    void Toggle(const glm::mat4& model);
    void Respawn();
    void SetSpawnHere();
    void OnSceneLoaded(const glm::mat4& model);

    void OnUpdate(float dt, const glm::mat4& model);

    bool IsActive() const { return m_Active; }
    bool IsGrounded() const { return m_IsGrounded; }

    FPSPhysicsSettings& GetSettings() { return m_Settings; }
    const FPSPhysicsSettings& GetSettings() const { return m_Settings; }

    const glm::vec3& GetFeetPosition() const { return m_FeetPos; }
    const glm::vec3& GetVelocity() const { return m_Velocity; }

private:
    bool OverlapsWorld(const glm::vec3& feetPos, const glm::mat4& invModel) const;
    float ComputeSafetyFloorY(const glm::mat4& model) const;
    bool TryMoveHorizontalAxis(int axis, float delta, const glm::mat4& invModel);
    void MoveVertical(float delta, const glm::mat4& invModel);

    Camera& m_Camera;
    Window& m_Window;
    const VoxelGrid& m_VoxelGrid;
    FPSPhysicsSettings m_Settings{};

    bool m_Active = false;
    bool m_IsGrounded = false;
    bool m_HasSpawn = false;

    double m_LastMouseX = 0.0;
    double m_LastMouseY = 0.0;

    glm::vec3 m_FeetPos = glm::vec3(0.0f);
    glm::vec3 m_Velocity = glm::vec3(0.0f);
    glm::vec3 m_SpawnFeetPos = glm::vec3(0.0f);
    float m_SmoothedEyeY = 0.0f;
};

} // namespace gs::physics
