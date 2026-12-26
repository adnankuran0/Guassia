#include "Physics/VoxelGrid.h"
#include "glm/gtc/packing.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <unordered_map>

namespace gs::physics {

void VoxelGrid::Clear()
{
    m_Occupied.clear();
    m_BoundsMin = glm::vec3(0.0f);
    m_BoundsMax = glm::vec3(0.0f);
    m_HasBounds = false;
    m_LastBuildMs = 0.0f;
    m_SourceGaussianCount = 0;
}

void VoxelGrid::Build(
    const std::vector<gs::Gaussian>& gaussians,
    const VoxelBuildSettings& settings,
    const std::atomic<bool>* cancelToken)
{
    const auto startTime = std::chrono::steady_clock::now();

    m_Occupied.clear();
    m_BoundsMin = glm::vec3(0.0f);
    m_BoundsMax = glm::vec3(0.0f);
    m_HasBounds = false;
    m_SourceGaussianCount = gaussians.size();

    VoxelBuildSettings clean = settings;
    clean.voxelSize = std::max(0.01f, clean.voxelSize);
    clean.minOpacity = std::clamp(clean.minOpacity, 0.0f, 1.0f);
    clean.minScale = std::max(0.0f, clean.minScale);
    clean.maxScale = std::max(clean.minScale, clean.maxScale);
    clean.scaleRadiusFactor = std::max(0.0f, clean.scaleRadiusFactor);
    clean.minGaussiansPerVoxel = std::max(1, clean.minGaussiansPerVoxel);
    m_Settings = clean;

    if (gaussians.empty())
    {
        m_LastBuildMs = 0.0f;
        return;
    }

    const float voxelSize = clean.voxelSize;
    const float invVoxel = 1.0f / voxelSize;
    const float maxStampRadius = voxelSize * 3.0f;
    const bool useCounts = clean.minGaussiansPerVoxel > 1;

    std::unordered_map<VoxelCoord, uint16_t, VoxelCoordHash> counts;

    auto recordVoxel = [&](const VoxelCoord& c)
    {
        if (useCounts)
        {
            uint16_t& cnt = counts[c];
            if (cnt < std::numeric_limits<uint16_t>::max())
                ++cnt;
        }
        else
        {
            m_Occupied.insert(c);
        }
    };

    const size_t n = gaussians.size();
    for (size_t i = 0; i < n; ++i)
    {
        if ((i & 4095u) == 0u && cancelToken && cancelToken->load(std::memory_order_relaxed))
        {
            Clear();
            return;
        }

        const gs::Gaussian& g = gaussians[i];
        const float px = g.pos[0];
        const float py = g.pos[1];
        const float pz = g.pos[2];

        if (!std::isfinite(px) || !std::isfinite(py) || !std::isfinite(pz))
            continue;

        const glm::vec2 sxy = glm::unpackHalf2x16(g.scaleXY);
        const glm::vec2 szo = glm::unpackHalf2x16(g.scaleZ_opacity);
        const float sx = sxy.x;
        const float sy = sxy.y;
        const float sz = szo.x;
        const float opacity = szo.y;

        if (!std::isfinite(sx) || !std::isfinite(sy) || !std::isfinite(sz) || !std::isfinite(opacity))
            continue;

        if (opacity < clean.minOpacity)
            continue;

        const float maxAxis = std::max({ std::fabs(sx), std::fabs(sy), std::fabs(sz) });
        if (maxAxis < clean.minScale || maxAxis > clean.maxScale)
            continue;

        const float r = std::min(maxAxis * clean.scaleRadiusFactor, maxStampRadius);
        const glm::vec3 pos(px, py, pz);

        if (r <= 0.5f * voxelSize)
        {
            recordVoxel(WorldToVoxel(pos));
        }
        else
        {
            const glm::vec3 rVec(r);
            const VoxelCoord cMin = WorldToVoxel(pos - rVec);
            const VoxelCoord cMax = WorldToVoxel(pos + rVec);
            const float rSq = r * r;

            for (int32_t z = cMin.z; z <= cMax.z; ++z)
            {
                const float cz = (static_cast<float>(z) + 0.5f) * voxelSize;
                const float dz = cz - pz;
                for (int32_t y = cMin.y; y <= cMax.y; ++y)
                {
                    const float cy = (static_cast<float>(y) + 0.5f) * voxelSize;
                    const float dy = cy - py;
                    const float dyzSq = dy * dy + dz * dz;
                    if (dyzSq > rSq)
                        continue;

                    for (int32_t x = cMin.x; x <= cMax.x; ++x)
                    {
                        const float cx = (static_cast<float>(x) + 0.5f) * voxelSize;
                        const float dx = cx - px;
                        if (dx * dx + dyzSq <= rSq)
                        {
                            recordVoxel(VoxelCoord{ x, y, z });
                        }
                    }
                }
            }
        }
    }

    if (cancelToken && cancelToken->load(std::memory_order_relaxed))
    {
        Clear();
        return;
    }

    if (useCounts)
    {
        const uint16_t threshold = static_cast<uint16_t>(std::min<int>(
            clean.minGaussiansPerVoxel,
            static_cast<int>(std::numeric_limits<uint16_t>::max())));
        m_Occupied.reserve(counts.size() / 2 + 1);
        for (const auto& [coord, cnt] : counts)
        {
            if (cnt >= threshold)
                m_Occupied.insert(coord);
        }
    }

    if (!m_Occupied.empty())
    {
        int32_t minX = std::numeric_limits<int32_t>::max();
        int32_t minY = std::numeric_limits<int32_t>::max();
        int32_t minZ = std::numeric_limits<int32_t>::max();
        int32_t maxX = std::numeric_limits<int32_t>::min();
        int32_t maxY = std::numeric_limits<int32_t>::min();
        int32_t maxZ = std::numeric_limits<int32_t>::min();

        for (const VoxelCoord& c : m_Occupied)
        {
            minX = std::min(minX, c.x);
            minY = std::min(minY, c.y);
            minZ = std::min(minZ, c.z);
            maxX = std::max(maxX, c.x);
            maxY = std::max(maxY, c.y);
            maxZ = std::max(maxZ, c.z);
        }

        m_BoundsMin = glm::vec3(
            static_cast<float>(minX) * voxelSize,
            static_cast<float>(minY) * voxelSize,
            static_cast<float>(minZ) * voxelSize);
        m_BoundsMax = glm::vec3(
            static_cast<float>(maxX + 1) * voxelSize,
            static_cast<float>(maxY + 1) * voxelSize,
            static_cast<float>(maxZ + 1) * voxelSize);
        m_HasBounds = true;
    }

    (void)invVoxel;
    const auto endTime = std::chrono::steady_clock::now();
    m_LastBuildMs = std::chrono::duration<float, std::milli>(endTime - startTime).count();
}

VoxelCoord VoxelGrid::WorldToVoxel(const glm::vec3& localPos) const
{
    const float invVoxel = 1.0f / std::max(0.01f, m_Settings.voxelSize);
    return VoxelCoord{
        static_cast<int32_t>(std::floor(localPos.x * invVoxel)),
        static_cast<int32_t>(std::floor(localPos.y * invVoxel)),
        static_cast<int32_t>(std::floor(localPos.z * invVoxel))
    };
}

void VoxelGrid::VoxelToBounds(const VoxelCoord& c, glm::vec3& outMin, glm::vec3& outMax) const
{
    const float s = std::max(0.01f, m_Settings.voxelSize);
    outMin = glm::vec3(
        static_cast<float>(c.x) * s,
        static_cast<float>(c.y) * s,
        static_cast<float>(c.z) * s);
    outMax = outMin + glm::vec3(s);
}

bool VoxelGrid::IsOccupied(const VoxelCoord& c) const
{
    return m_Occupied.find(c) != m_Occupied.end();
}

bool VoxelGrid::OverlapsAABB(const glm::vec3& minLocal, const glm::vec3& maxLocal) const
{
    if (m_Occupied.empty())
        return false;

    constexpr float kEps = 1e-4f;
    const glm::vec3 adjMax = glm::max(minLocal, maxLocal - glm::vec3(kEps));
    const VoxelCoord cMin = WorldToVoxel(minLocal + glm::vec3(kEps));
    const VoxelCoord cMax = WorldToVoxel(adjMax);

    for (int32_t z = cMin.z; z <= cMax.z; ++z)
    {
        for (int32_t y = cMin.y; y <= cMax.y; ++y)
        {
            for (int32_t x = cMin.x; x <= cMax.x; ++x)
            {
                if (m_Occupied.find(VoxelCoord{ x, y, z }) != m_Occupied.end())
                    return true;
            }
        }
    }
    return false;
}

void VoxelGrid::CollectNearbyVoxels(
    const glm::vec3& centerLocal,
    float radiusLocal,
    size_t maxCount,
    std::vector<VoxelCoord>& outVoxels) const
{
    outVoxels.clear();
    if (m_Occupied.empty() || maxCount == 0 || radiusLocal <= 0.0f)
        return;

    const float s = std::max(0.01f, m_Settings.voxelSize);
    const int32_t vRadius = std::clamp(static_cast<int32_t>(std::ceil(radiusLocal / s)), 1, 24);
    const VoxelCoord center = WorldToVoxel(centerLocal);
    const float rSq = radiusLocal * radiusLocal;

    outVoxels.reserve(std::min<size_t>(maxCount, 1024));

    for (int32_t dz = -vRadius; dz <= vRadius; ++dz)
    {
        const int32_t z = center.z + dz;
        const float fz = (static_cast<float>(z) + 0.5f) * s - centerLocal.z;
        for (int32_t dy = -vRadius; dy <= vRadius; ++dy)
        {
            const int32_t y = center.y + dy;
            const float fy = (static_cast<float>(y) + 0.5f) * s - centerLocal.y;
            const float fyzSq = fy * fy + fz * fz;
            if (fyzSq > rSq)
                continue;

            for (int32_t dx = -vRadius; dx <= vRadius; ++dx)
            {
                const int32_t x = center.x + dx;
                const float fx = (static_cast<float>(x) + 0.5f) * s - centerLocal.x;
                if (fx * fx + fyzSq > rSq)
                    continue;

                const VoxelCoord c{ x, y, z };
                if (m_Occupied.find(c) != m_Occupied.end())
                {
                    outVoxels.push_back(c);
                    if (outVoxels.size() >= maxCount)
                        return;
                }
            }
        }
    }
}

void VoxelGrid::CollectNearbySurfaceVoxels(
    const glm::vec3& centerLocal,
    const glm::vec3& forwardLocal,
    float radiusLocal,
    size_t maxCount,
    std::vector<SurfaceVoxel>& outVoxels) const
{
    outVoxels.clear();
    if (m_Occupied.empty() || maxCount == 0 || radiusLocal <= 0.0f)
        return;

    const float s = std::max(0.01f, m_Settings.voxelSize);
    const int32_t vRadius = std::clamp(static_cast<int32_t>(std::ceil(radiusLocal / s)), 1, 32);
    const VoxelCoord center = WorldToVoxel(centerLocal);
    const float rSq = radiusLocal * radiusLocal;
    const float behindThreshold = -s * 2.0f;

    outVoxels.reserve(std::min<size_t>(maxCount, 2048));

    auto tryVisit = [&](int32_t dx, int32_t dy, int32_t dz) -> bool
    {
        const int32_t x = center.x + dx;
        const int32_t y = center.y + dy;
        const int32_t z = center.z + dz;

        const float rx = (static_cast<float>(x) + 0.5f) * s - centerLocal.x;
        const float ry = (static_cast<float>(y) + 0.5f) * s - centerLocal.y;
        const float rz = (static_cast<float>(z) + 0.5f) * s - centerLocal.z;
        if (rx * rx + ry * ry + rz * rz > rSq)
            return false;

        if (rx * forwardLocal.x + ry * forwardLocal.y + rz * forwardLocal.z < behindThreshold)
            return false;

        const VoxelCoord c{ x, y, z };
        if (m_Occupied.find(c) == m_Occupied.end())
            return false;

        uint8_t mask = 0;
        if (!IsOccupied(VoxelCoord{ x - 1, y, z })) mask |= (1u << 0);
        if (!IsOccupied(VoxelCoord{ x + 1, y, z })) mask |= (1u << 1);
        if (!IsOccupied(VoxelCoord{ x, y - 1, z })) mask |= (1u << 2);
        if (!IsOccupied(VoxelCoord{ x, y + 1, z })) mask |= (1u << 3);
        if (!IsOccupied(VoxelCoord{ x, y, z - 1 })) mask |= (1u << 4);
        if (!IsOccupied(VoxelCoord{ x, y, z + 1 })) mask |= (1u << 5);

        if (mask == 0)
            return false;

        outVoxels.push_back(SurfaceVoxel{ c, mask });
        return outVoxels.size() >= maxCount;
    };

    // Expand outward by Chebyshev shell so closest voxels are always collected first in all directions
    for (int32_t r = 0; r <= vRadius; ++r)
    {
        for (int32_t dz = -r; dz <= r; ++dz)
        {
            for (int32_t dy = -r; dy <= r; ++dy)
            {
                for (int32_t dx = -r; dx <= r; ++dx)
                {
                    if (std::max({ std::abs(dx), std::abs(dy), std::abs(dz) }) != r)
                        continue;

                    if (tryVisit(dx, dy, dz))
                        return;
                }
            }
        }
    }
}

glm::vec3 VoxelGrid::ComputeDefaultSpawnLocal(float playerHeightLocal, float playerRadiusLocal) const
{
    if (!m_HasBounds)
        return glm::vec3(0.0f);

    const float s = std::max(0.01f, m_Settings.voxelSize);
    const float centerX = (m_BoundsMin.x + m_BoundsMax.x) * 0.5f;
    const float centerZ = (m_BoundsMin.z + m_BoundsMax.z) * 0.5f;

    const float stepY = std::max(s * 0.5f, 0.05f);
    // In Y-down space: top is m_BoundsMin.y, floor is m_BoundsMax.y
    const float topY = m_BoundsMin.y;
    const float bottomY = m_BoundsMax.y;

    for (float y = topY; y <= bottomY; y += stepY)
    {
        const glm::vec3 minBox(centerX - playerRadiusLocal, y - playerHeightLocal, centerZ - playerRadiusLocal);
        const glm::vec3 maxBox(centerX + playerRadiusLocal, y, centerZ + playerRadiusLocal);
        if (!OverlapsAABB(minBox, maxBox))
        {
            const glm::vec3 belowMin(centerX - playerRadiusLocal, y, centerZ - playerRadiusLocal);
            const glm::vec3 belowMax(centerX + playerRadiusLocal, y + stepY, centerZ + playerRadiusLocal);
            if (OverlapsAABB(belowMin, belowMax))
                return glm::vec3(centerX, y, centerZ);
        }
    }

    return glm::vec3(centerX, bottomY - s, centerZ);
}

} // namespace gs::physics
