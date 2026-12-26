#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <vector>
#include <string>
#include "glm/glm.hpp"

namespace gs
{

enum class CropShape : uint32_t
{
	None = 0,
	Box = 1,
	Sphere = 2
};

struct CropSettings
{
	CropShape shape = CropShape::None;
	bool invert = false;
	bool showWireframe = true;
	glm::vec3 boxMin = glm::vec3(-5.0f);
	glm::vec3 boxMax = glm::vec3(5.0f);
	glm::vec3 sphereCenter = glm::vec3(0.0f);
	float sphereRadius = 5.0f;

	bool Contains(const glm::vec3& p) const
	{
		if (shape == CropShape::None)
			return true;
		bool inside = true;
		if (shape == CropShape::Box)
		{
			inside = (p.x >= boxMin.x && p.x <= boxMax.x &&
				      p.y >= boxMin.y && p.y <= boxMax.y &&
				      p.z >= boxMin.z && p.z <= boxMax.z);
		}
		else if (shape == CropShape::Sphere)
		{
			const glm::vec3 d = p - sphereCenter;
			inside = glm::dot(d, d) <= (sphereRadius * sphereRadius);
		}
		return invert ? !inside : inside;
	}
};

struct ExportOptions
{
	glm::mat4 modelTransform = glm::mat4(1.0f);
	bool applyTransform = false;
	CropSettings crop{};
};

struct Gaussian
{
	float pos[3];
	uint32_t scaleXY;
	uint32_t scaleZ_opacity;
	uint32_t rotXY;
	uint32_t rotZ_colorR;
	uint32_t colorGB;
};
static_assert(sizeof(Gaussian) == 32, "Gaussian must be 32 bytes");

struct SHData
{
	uint32_t c[23];
};
static_assert(sizeof(SHData) == 92, "SHData must be 92 bytes");

struct GaussianScene
{
	std::vector<Gaussian> gaussians;
	std::vector<SHData> sh;
	int shDegree = 0;
};

struct ExportStats
{
	size_t totalCount = 0;
	size_t exportedCount = 0;
	size_t skippedDeleted = 0;
};

class PLYLoader
{
public:
	using ProgressCallback = std::function<void(float progress, const std::string& stage)>;

	static bool PeekHeaderInfo(const std::string& path, size_t& outVertexCount, int& outShDegree);

	static GaussianScene LoadGaussianData(
		const std::string& path,
		const ProgressCallback& onProgress = nullptr,
		const std::atomic<bool>* cancelToken = nullptr);

	static ExportStats SaveGaussianData(
		const std::string& path,
		const GaussianScene& scene,
		const std::vector<uint32_t>* states = nullptr,
		const ProgressCallback& onProgress = nullptr,
		const std::atomic<bool>* cancelToken = nullptr,
		const ExportOptions& options = {});
};

}
