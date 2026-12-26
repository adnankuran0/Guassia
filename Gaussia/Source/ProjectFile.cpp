#include "ProjectFile.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <locale>
#include <sstream>

namespace gs {

namespace {

std::string Trim(const std::string& s)
{
    size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r' || s[start] == '\n'))
        ++start;
    size_t end = s.size();
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r' || s[end - 1] == '\n'))
        --end;
    return s.substr(start, end - start);
}

std::string ReadRestOfLine(std::istringstream& iss)
{
    std::string rest;
    std::getline(iss, rest);
    return Trim(rest);
}

} // namespace

std::vector<std::pair<uint32_t, uint32_t>> ProjectFile::EncodeStateRanges(
    const std::vector<uint32_t>& states,
    uint32_t flag)
{
    std::vector<std::pair<uint32_t, uint32_t>> ranges;
    const size_t n = states.size();
    size_t i = 0;
    while (i < n)
    {
        if ((states[i] & flag) == 0u)
        {
            ++i;
            continue;
        }
        const size_t start = i;
        while (i < n && (states[i] & flag) != 0u)
            ++i;
        ranges.emplace_back(static_cast<uint32_t>(start), static_cast<uint32_t>(i - start));
    }
    return ranges;
}

void ProjectFile::DecodeStateRanges(
    uint32_t count,
    const std::vector<std::pair<uint32_t, uint32_t>>& ranges,
    uint32_t flag,
    std::vector<uint32_t>& outStates)
{
    if (outStates.size() < count)
        outStates.resize(count, 0u);

    for (const auto& [start, length] : ranges)
    {
        if (start >= count || length == 0)
            continue;
        const uint32_t end = start + std::min<uint32_t>(length, count - start);
        for (uint32_t i = start; i < end; ++i)
            outStates[i] |= flag;
    }
}

bool ProjectFile::Save(const std::string& projectPath, const ProjectData& data, std::string& outError)
{
    outError.clear();
    const std::filesystem::path destPath(projectPath);
    const std::filesystem::path tmpPath(projectPath + ".tmp");

    auto cleanupTmp = [&]()
    {
        std::error_code ec;
        std::filesystem::remove(tmpPath, ec);
    };

    try
    {
        std::ofstream ofs(tmpPath, std::ios::binary | std::ios::trunc);
        if (!ofs.is_open())
        {
            outError = "Failed to open project file for writing: " + projectPath;
            return false;
        }
        ofs.imbue(std::locale::classic());
        ofs << std::setprecision(9);

        ofs << "GAUSSIA_PROJECT 1\n";

        std::string plyAbs = data.plyPath;
        std::string plyRel;
        if (!data.plyPath.empty())
        {
            std::error_code ec;
            const std::filesystem::path absPath = std::filesystem::absolute(std::filesystem::path(data.plyPath), ec);
            if (!ec)
            {
                plyAbs = absPath.string();
                const std::filesystem::path projDir = std::filesystem::absolute(destPath, ec).parent_path();
                if (!ec)
                {
                    ec.clear();
                    const std::filesystem::path relPath = std::filesystem::relative(absPath, projDir, ec);
                    if (!ec && !relPath.empty())
                        plyRel = relPath.generic_string();
                }
            }
        }

        if (!plyRel.empty())
            ofs << "ply_rel " << plyRel << "\n";
        ofs << "ply_abs " << plyAbs << "\n";
        ofs << "gaussian_count " << data.sourceGaussianCount << "\n";

        ofs << "camera " << data.cameraPos.x << " " << data.cameraPos.y << " " << data.cameraPos.z
            << " " << data.cameraYaw << " " << data.cameraPitch << "\n";

        ofs << "render " << data.renderSettings.rotationSpeed << " " << data.renderSettings.modelScale
            << " " << data.renderSettings.gaussianScale << " " << data.renderSettings.shDegree << "\n";

        ofs << "transform "
            << data.renderSettings.modelPosition.x << " " << data.renderSettings.modelPosition.y << " " << data.renderSettings.modelPosition.z << " "
            << data.renderSettings.modelRotation.x << " " << data.renderSettings.modelRotation.y << " " << data.renderSettings.modelRotation.z << "\n";

        ofs << "crop " << static_cast<uint32_t>(data.cropSettings.shape) << " "
            << (data.cropSettings.invert ? 1 : 0) << " "
            << (data.cropSettings.showWireframe ? 1 : 0) << " "
            << data.cropSettings.boxMin.x << " " << data.cropSettings.boxMin.y << " " << data.cropSettings.boxMin.z << " "
            << data.cropSettings.boxMax.x << " " << data.cropSettings.boxMax.y << " " << data.cropSettings.boxMax.z << " "
            << data.cropSettings.sphereCenter.x << " " << data.cropSettings.sphereCenter.y << " " << data.cropSettings.sphereCenter.z << " "
            << data.cropSettings.sphereRadius << "\n";

        for (const auto& bm : data.bookmarks)
        {
            ofs << "bookmark "
                << bm.yaw << " " << bm.pitch << " "
                << bm.position.x << " " << bm.position.y << " " << bm.position.z
                << " " << bm.name << "\n";
        }

        ofs << "voxel " << data.voxelSettings.voxelSize << " " << data.voxelSettings.minOpacity
            << " " << data.voxelSettings.minScale << " " << data.voxelSettings.maxScale
            << " " << data.voxelSettings.scaleRadiusFactor << " " << data.voxelSettings.minGaussiansPerVoxel << "\n";

        ofs << "xray " << (data.xray ? 1 : 0) << "\n";

        ofs << "measure_cfg " << data.measureUnitScale << " " << data.measureUnitIndex
            << " " << (data.measureShowComponents ? 1 : 0) << "\n";

        for (const auto& d : data.distances)
        {
            ofs << "dist "
                << d.pointA.x << " " << d.pointA.y << " " << d.pointA.z << " "
                << d.pointB.x << " " << d.pointB.y << " " << d.pointB.z << "\n";
        }

        for (const auto& poly : data.polylines)
        {
            ofs << "poly " << (poly.closed ? 1 : 0) << " " << poly.points.size();
            for (const auto& p : poly.points)
                ofs << " " << p.x << " " << p.y << " " << p.z;
            ofs << "\n";
        }

        for (const auto& ang : data.angles)
        {
            ofs << "angle "
                << ang.pointA.x << " " << ang.pointA.y << " " << ang.pointA.z << " "
                << ang.vertexB.x << " " << ang.vertexB.y << " " << ang.vertexB.z << " "
                << ang.pointC.x << " " << ang.pointC.y << " " << ang.pointC.z << "\n";
        }

        for (const auto& [start, length] : data.deletedRanges)
            ofs << "del " << start << " " << length << "\n";

        for (const auto& [start, length] : data.hiddenRanges)
            ofs << "hid " << start << " " << length << "\n";

        ofs.flush();
        if (!ofs.good())
        {
            ofs.close();
            cleanupTmp();
            outError = "Failed to write project file: " + projectPath;
            return false;
        }
        ofs.close();

        std::error_code ec;
        std::filesystem::remove(destPath, ec);
        ec.clear();
        std::filesystem::rename(tmpPath, destPath, ec);
        if (ec)
        {
            cleanupTmp();
            outError = "Failed to finalize project file: " + ec.message();
            return false;
        }
        return true;
    }
    catch (const std::exception& e)
    {
        cleanupTmp();
        outError = e.what();
        return false;
    }
}

bool ProjectFile::Load(const std::string& projectPath, ProjectData& outData, std::string& outError)
{
    outError.clear();
    outData = ProjectData{};

    std::ifstream ifs(projectPath, std::ios::binary);
    if (!ifs.is_open())
    {
        outError = "Failed to open project file: " + projectPath;
        return false;
    }

    std::string line;
    if (!std::getline(ifs, line))
    {
        outError = "Project file is empty.";
        return false;
    }

    {
        std::istringstream header(line);
        header.imbue(std::locale::classic());
        std::string magic;
        uint32_t ver = 0;
        if (!(header >> magic >> ver) || (magic != "GAUSSIA_PROJECT" && magic != "GUASSIA_PROJECT"))
        {
            outError = "Invalid Gaussia project file header.";
            return false;
        }
        if (ver != 1)
        {
            outError = "Unsupported Gaussia project version: " + std::to_string(ver);
            return false;
        }
        outData.version = ver;
    }

    std::string plyRel;
    std::string plyAbs;

    while (std::getline(ifs, line))
    {
        line = Trim(line);
        if (line.empty() || line[0] == '#')
            continue;

        std::istringstream iss(line);
        iss.imbue(std::locale::classic());
        std::string key;
        iss >> key;

        if (key == "ply_rel")
        {
            plyRel = ReadRestOfLine(iss);
        }
        else if (key == "ply_abs")
        {
            plyAbs = ReadRestOfLine(iss);
        }
        else if (key == "gaussian_count")
        {
            iss >> outData.sourceGaussianCount;
        }
        else if (key == "camera")
        {
            iss >> outData.cameraPos.x >> outData.cameraPos.y >> outData.cameraPos.z
                >> outData.cameraYaw >> outData.cameraPitch;
        }
        else if (key == "render")
        {
            iss >> outData.renderSettings.rotationSpeed >> outData.renderSettings.modelScale
                >> outData.renderSettings.gaussianScale >> outData.renderSettings.shDegree;
        }
        else if (key == "transform")
        {
            iss >> outData.renderSettings.modelPosition.x >> outData.renderSettings.modelPosition.y >> outData.renderSettings.modelPosition.z
                >> outData.renderSettings.modelRotation.x >> outData.renderSettings.modelRotation.y >> outData.renderSettings.modelRotation.z;
        }
        else if (key == "crop")
        {
            uint32_t shape = 0;
            int inv = 0;
            int wire = 1;
            if (iss >> shape >> inv >> wire
                    >> outData.cropSettings.boxMin.x >> outData.cropSettings.boxMin.y >> outData.cropSettings.boxMin.z
                    >> outData.cropSettings.boxMax.x >> outData.cropSettings.boxMax.y >> outData.cropSettings.boxMax.z
                    >> outData.cropSettings.sphereCenter.x >> outData.cropSettings.sphereCenter.y >> outData.cropSettings.sphereCenter.z
                    >> outData.cropSettings.sphereRadius)
            {
                if (shape > 2) shape = 0;
                outData.cropSettings.shape = static_cast<gs::CropShape>(shape);
                outData.cropSettings.invert = (inv != 0);
                outData.cropSettings.showWireframe = (wire != 0);
            }
        }
        else if (key == "bookmark")
        {
            gs::ui::CameraBookmark bm;
            if (iss >> bm.yaw >> bm.pitch >> bm.position.x >> bm.position.y >> bm.position.z)
            {
                bm.name = ReadRestOfLine(iss);
                if (bm.name.empty())
                    bm.name = "View " + std::to_string(outData.bookmarks.size() + 1);
                outData.bookmarks.push_back(std::move(bm));
            }
        }
        else if (key == "voxel")
        {
            iss >> outData.voxelSettings.voxelSize >> outData.voxelSettings.minOpacity
                >> outData.voxelSettings.minScale >> outData.voxelSettings.maxScale
                >> outData.voxelSettings.scaleRadiusFactor >> outData.voxelSettings.minGaussiansPerVoxel;
        }
        else if (key == "xray")
        {
            int flag = 1;
            if (iss >> flag)
                outData.xray = (flag != 0);
        }
        else if (key == "measure_cfg")
        {
            int show = 1;
            iss >> outData.measureUnitScale >> outData.measureUnitIndex >> show;
            outData.measureShowComponents = (show != 0);
        }
        else if (key == "dist")
        {
            gs::editor::Measurement m;
            if (iss >> m.pointA.x >> m.pointA.y >> m.pointA.z >> m.pointB.x >> m.pointB.y >> m.pointB.z)
                outData.distances.push_back(m);
        }
        else if (key == "poly")
        {
            int closed = 0;
            size_t count = 0;
            if (iss >> closed >> count)
            {
                gs::editor::PolylineMeasurement poly;
                poly.closed = (closed != 0);
                poly.points.reserve(count);
                for (size_t i = 0; i < count; ++i)
                {
                    glm::vec3 p{};
                    if (!(iss >> p.x >> p.y >> p.z))
                        break;
                    poly.points.push_back(p);
                }
                if (poly.points.size() >= 2)
                    outData.polylines.push_back(std::move(poly));
            }
        }
        else if (key == "angle")
        {
            gs::editor::AngleMeasurement a;
            if (iss >> a.pointA.x >> a.pointA.y >> a.pointA.z
                    >> a.vertexB.x >> a.vertexB.y >> a.vertexB.z
                    >> a.pointC.x >> a.pointC.y >> a.pointC.z)
            {
                outData.angles.push_back(a);
            }
        }
        else if (key == "del")
        {
            uint32_t start = 0;
            uint32_t len = 0;
            if (iss >> start >> len && len > 0)
                outData.deletedRanges.emplace_back(start, len);
        }
        else if (key == "hid")
        {
            uint32_t start = 0;
            uint32_t len = 0;
            if (iss >> start >> len && len > 0)
                outData.hiddenRanges.emplace_back(start, len);
        }
    }

    const std::filesystem::path projectDir = std::filesystem::path(projectPath).parent_path();
    std::error_code ec;
    if (!plyRel.empty())
    {
        const std::filesystem::path candidate = projectDir / std::filesystem::path(plyRel);
        if (std::filesystem::exists(candidate, ec) && !ec)
        {
            outData.plyPath = std::filesystem::absolute(candidate, ec).string();
        }
    }
    if (outData.plyPath.empty() && !plyAbs.empty())
    {
        outData.plyPath = plyAbs;
    }

    if (outData.plyPath.empty())
    {
        outError = "Project file does not specify a source PLY path.";
        return false;
    }

    return true;
}

} // namespace gs
