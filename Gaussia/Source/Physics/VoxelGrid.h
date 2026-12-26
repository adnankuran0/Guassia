#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <unordered_set>
#include <vector>
#include "glm/glm.hpp"
#include "PLYLoader.h"

namespace gs::physics {

struct VoxelBuildSettings
{
    float voxelSize = 0.05f;
    float minOpacity = 0.25f;
    float minScale = 0.005f;
    float maxScale = 2.5f;
    float scaleRadiusFactor = 1.0f;
    int minGaussiansPerVoxel = 4;
};

struct VoxelCoord
{
    int32_t x = 0;
    int32_t y = 0;
    int32_t z = 0;

    bool operator==(const VoxelCoord&) const = default;
};

struct VoxelCoordHash
{
    size_t operator()(const VoxelCoord& c) const noexcept
    {
        size_t h1 = static_cast<size_t>(static_cast<uint32_t>(c.x)) * 73856093u;
        size_t h2 = static_cast<size_t>(static_cast<uint32_t>(c.y)) * 19349663u;
        size_t h3 = static_cast<size_t>(static_cast<uint32_t>(c.z)) * 83492791u;
        return h1 ^ h2 ^ h3;
    }
};

struct SurfaceVoxel
{
    VoxelCoord coord;
    uint8_t exposedFaceMask = 0; // Bits 0..5: -X, +X, -Y, +Y, -Z, +Z
};

class VoxelGrid
{
public:
    void Clear();

    void Build(
        const std::vector<gs::Gaussian>& gaussians,
        const VoxelBuildSettings& settings,
        const std::atomic<bool>* cancelToken = nullptr);

    bool IsEmpty() const { return m_Occupied.empty(); }
    size_t GetOccupiedCount() const { return m_Occupied.size(); }
    size_t GetSourceGaussianCount() const { return m_SourceGaussianCount; }
    float GetLastBuildMs() const { return m_LastBuildMs; }
    const VoxelBuildSettings& GetSettings() const { return m_Settings; }

    bool HasBounds() const { return m_HasBounds; }
    const glm::vec3& GetBoundsMin() const { return m_BoundsMin; }
    const glm::vec3& GetBoundsMax() const { return m_BoundsMax; }

    VoxelCoord WorldToVoxel(const glm::vec3& localPos) const;
    void VoxelToBounds(const VoxelCoord& c, glm::vec3& outMin, glm::vec3& outMax) const;

    bool IsOccupied(const VoxelCoord& c) const;
    bool OverlapsAABB(const glm::vec3& minLocal, const glm::vec3& maxLocal) const;

    void CollectNearbyVoxels(
        const glm::vec3& centerLocal,
        float radiusLocal,
        size_t maxCount,
        std::vector<VoxelCoord>& outVoxels) const;

    void CollectNearbySurfaceVoxels(
        const glm::vec3& centerLocal,
        const glm::vec3& forwardLocal,
        float radiusLocal,
        size_t maxCount,
        std::vector<SurfaceVoxel>& outVoxels) const;

    glm::vec3 ComputeDefaultSpawnLocal(float playerHeightLocal, float playerRadiusLocal) const;

private:
    std::unordered_set<VoxelCoord, VoxelCoordHash> m_Occupied;
    VoxelBuildSettings m_Settings{};
    glm::vec3 m_BoundsMin = glm::vec3(0.0f);
    glm::vec3 m_BoundsMax = glm::vec3(0.0f);
    bool m_HasBounds = false;
    float m_LastBuildMs = 0.0f;
    size_t m_SourceGaussianCount = 0;
};

} // namespace gs::physics
