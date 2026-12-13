#include "PLYLoader.h"
#define TINYPLY_IMPLEMENTATION
#include "tinyply.h"
#include <fstream>
#include <cmath>
#include <algorithm>
#include <stdexcept>

using namespace gs;

GaussianScene PLYLoader::LoadGaussianData(const std::string& path)
{
	std::ifstream ss(path, std::ios::binary);
	if (ss.fail())
	{
		throw std::runtime_error("Cant open file: " + path);
	}

	tinyply::PlyFile file;
	file.parse_header(ss);

	std::shared_ptr<tinyply::PlyData> pos, scale, rot, opacity, f_dc, f_rest;

	pos = file.request_properties_from_element("vertex", { "x", "y", "z" });
	scale = file.request_properties_from_element("vertex", { "scale_0", "scale_1", "scale_2" });
	rot = file.request_properties_from_element("vertex", { "rot_0", "rot_1", "rot_2", "rot_3" });
	bool isLinearOpacity = false;
	try
	{
		opacity = file.request_properties_from_element("vertex", { "opacity" });
	}
	catch (const std::exception&)
	{
		opacity = file.request_properties_from_element("vertex", { "opacity_linear" });
		isLinearOpacity = true;
	}
	f_dc = file.request_properties_from_element("vertex", { "f_dc_0", "f_dc_1", "f_dc_2" });

	int shDegree = 0;
	int restPerChannel = 0;
	const int candidates[3][2] = { { 3, 15 }, { 2, 8 }, { 1, 3 } };
	for (const auto& cand : candidates)
	{
		try
		{
			std::vector<std::string> rest_names;
			rest_names.reserve(cand[1] * 3);
			for (int i = 0; i < cand[1] * 3; ++i)
				rest_names.push_back("f_rest_" + std::to_string(i));
			f_rest = file.request_properties_from_element("vertex", rest_names);
			shDegree = cand[0];
			restPerChannel = cand[1];
			break;
		}
		catch (const std::exception&)
		{
		}
	}

	file.read(ss);

	const size_t count = pos->count;
	const float* p_pos = reinterpret_cast<const float*>(pos->buffer.get());
	const float* p_scale = reinterpret_cast<const float*>(scale->buffer.get());
	const float* p_rot = reinterpret_cast<const float*>(rot->buffer.get());
	const float* p_opac = reinterpret_cast<const float*>(opacity->buffer.get());
	const float* p_dc = reinterpret_cast<const float*>(f_dc->buffer.get());

	constexpr float SH_C0 = 0.28209479177387814f;
	GaussianScene scene;
	scene.shDegree = shDegree;
	scene.gaussians.resize(count);
	scene.sh.resize(count);

	for (size_t i = 0; i < count; ++i)
	{
		Gaussian& g = scene.gaussians[i];

		g.pos[0] = p_pos[i * 3];
		g.pos[1] = p_pos[i * 3 + 1];
		g.pos[2] = p_pos[i * 3 + 2];

		g.scale[0] = std::exp(p_scale[i * 3]);
		g.scale[1] = std::exp(p_scale[i * 3 + 1]);
		g.scale[2] = std::exp(p_scale[i * 3 + 2]);

		float qw = p_rot[i * 4];
		float qx = p_rot[i * 4 + 1];
		float qy = p_rot[i * 4 + 2];
		float qz = p_rot[i * 4 + 3];
		float len = std::sqrt(qw * qw + qx * qx + qy * qy + qz * qz);
		if (len > 1e-8f)
		{
			float inv_len = 1.0f / len;
			g.rot[0] = qw * inv_len;
			g.rot[1] = qx * inv_len;
			g.rot[2] = qy * inv_len;
			g.rot[3] = qz * inv_len;
		}
		else
		{
			g.rot[0] = 1.0f;
			g.rot[1] = 0.0f;
			g.rot[2] = 0.0f;
			g.rot[3] = 0.0f;
		}

		g.opacity = isLinearOpacity
			? std::clamp(p_opac[i], 0.0f, 1.0f)
			: 1.0f / (1.0f + std::exp(-p_opac[i]));

		g.color[0] = 0.5f + SH_C0 * p_dc[i * 3];
		g.color[1] = 0.5f + SH_C0 * p_dc[i * 3 + 1];
		g.color[2] = 0.5f + SH_C0 * p_dc[i * 3 + 2];
	}

	if (restPerChannel > 0 && f_rest)
	{
		const float* p_rest = reinterpret_cast<const float*>(f_rest->buffer.get());
		const size_t restStride = static_cast<size_t>(restPerChannel) * 3;
		for (size_t i = 0; i < count; ++i)
		{
			const float* src = p_rest + i * restStride;
			float* dst = scene.sh[i].c;
			for (int j = 0; j < restPerChannel; ++j)
			{
				dst[j * 3 + 0] = src[j];
				dst[j * 3 + 1] = src[restPerChannel + j];
				dst[j * 3 + 2] = src[restPerChannel * 2 + j];
			}
		}
	}

	return scene;
}
