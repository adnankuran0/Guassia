#pragma once
#include <vector>
#include <string>

namespace gs
{

struct Gaussian
{
	float pos[3];
	float scale[3];
	float rot[4];
	float color[3];
	float opacity;
};

struct SHData
{
	float c[45];
};

struct GaussianScene
{
	std::vector<Gaussian> gaussians;
	std::vector<SHData> sh;
	int shDegree = 0;
};

class PLYLoader
{
public:
	static GaussianScene LoadGaussianData(const std::string& path);
};

}
