#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <vector>
#include <string>

namespace gs
{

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

	static GaussianScene LoadGaussianData(
		const std::string& path,
		const ProgressCallback& onProgress = nullptr,
		const std::atomic<bool>* cancelToken = nullptr);

	static ExportStats SaveGaussianData(
		const std::string& path,
		const GaussianScene& scene,
		const std::vector<uint32_t>* states = nullptr,
		const ProgressCallback& onProgress = nullptr,
		const std::atomic<bool>* cancelToken = nullptr);
};

}
