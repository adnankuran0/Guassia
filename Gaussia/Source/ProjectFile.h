#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>
#include "glm/glm.hpp"
#include "Editor/MeasureTool.h"
#include "PLYLoader.h"
#include "Physics/VoxelGrid.h"
#include "UI/Panels/InspectorPanel.h"

namespace gs {

struct ProjectData
{
    uint32_t version = 1;
    std::string plyPath;
    size_t sourceGaussianCount = 0;

    // Camera
    glm::vec3 cameraPos = glm::vec3(0.0f, 0.0f, 3.0f);
    float cameraYaw = -90.0f;
    float cameraPitch = 0.0f;

    // Render & physics settings
    gs::ui::RenderSettings renderSettings{};
    gs::physics::VoxelBuildSettings voxelSettings{};
    gs::CropSettings cropSettings{};
    bool xray = true;

    // Camera bookmarks
    std::vector<gs::ui::CameraBookmark> bookmarks;

    // Measurements
    float measureUnitScale = 1.0f;
    int measureUnitIndex = 0;
    bool measureShowComponents = true;
    std::vector<gs::editor::Measurement> distances;
    std::vector<gs::editor::PolylineMeasurement> polylines;
    std::vector<gs::editor::AngleMeasurement> angles;

    // Splat state RLE ranges: { startIndex, length }
    std::vector<std::pair<uint32_t, uint32_t>> deletedRanges;
    std::vector<std::pair<uint32_t, uint32_t>> hiddenRanges;
};

class ProjectFile
{
public:
    static std::vector<std::pair<uint32_t, uint32_t>> EncodeStateRanges(
        const std::vector<uint32_t>& states,
        uint32_t flag);

    static void DecodeStateRanges(
        uint32_t count,
        const std::vector<std::pair<uint32_t, uint32_t>>& ranges,
        uint32_t flag,
        std::vector<uint32_t>& outStates);

    static bool Save(const std::string& projectPath, const ProjectData& data, std::string& outError);
    static bool Load(const std::string& projectPath, ProjectData& outData, std::string& outError);
};

} // namespace gs
