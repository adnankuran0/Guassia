#pragma once
#include <vector>
#include <string>

namespace gs
{

struct Gaussian
{
	float pos[3];
	float scale[3];
	float rot[4]; // quat
	float color[3];
	float opacity;
};

class PLYLoader
{
public:
	static std::vector<Gaussian> LoadGaussianData(const std::string& path);
};

}
