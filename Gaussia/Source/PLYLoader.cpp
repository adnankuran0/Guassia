#include "PLYLoader.h"
#include "Editor/SplatState.h"
#define TINYPLY_IMPLEMENTATION
#include "tinyply.h"
#include <filesystem>
#include <fstream>
#include <sstream>
#include <streambuf>
#include <cmath>
#include <algorithm>
#include <stdexcept>
#include "glm/glm.hpp"
#include "glm/gtc/packing.hpp"
#include "glm/gtc/quaternion.hpp"

using namespace gs;

namespace
{

class CancelledException : public std::runtime_error
{
public:
	CancelledException() : std::runtime_error("PLY loading cancelled") {}
};

class ProgressStreamBuf : public std::streambuf
{
public:
	ProgressStreamBuf(
		std::streambuf* inner,
		std::streamsize totalBytes,
		float baseProgress,
		float progressSpan,
		const PLYLoader::ProgressCallback& onProgress,
		const std::string& stage,
		const std::atomic<bool>* cancelToken)
		: m_Inner(inner)
		, m_TotalBytes(totalBytes)
		, m_BaseProgress(baseProgress)
		, m_ProgressSpan(progressSpan)
		, m_OnProgress(onProgress)
		, m_Stage(stage)
		, m_CancelToken(cancelToken)
	{
	}

protected:
	int_type underflow() override
	{
		return m_Inner->sgetc();
	}

	int_type uflow() override
	{
		int_type ch = m_Inner->sbumpc();
		if (ch != traits_type::eof())
			AdvanceBytes(1);
		return ch;
	}

	std::streamsize xsgetn(char* s, std::streamsize count) override
	{
		std::streamsize n = m_Inner->sgetn(s, count);
		if (n > 0)
			AdvanceBytes(n);
		return n;
	}

	pos_type seekoff(off_type off, std::ios_base::seekdir dir, std::ios_base::openmode which) override
	{
		pos_type pos = m_Inner->pubseekoff(off, dir, which);
		if (pos != pos_type(off_type(-1)) && (which & std::ios_base::in))
		{
			m_BytesRead = static_cast<std::streamsize>(pos);
		}
		return pos;
	}

	pos_type seekpos(pos_type pos, std::ios_base::openmode which) override
	{
		pos_type res = m_Inner->pubseekpos(pos, which);
		if (res != pos_type(off_type(-1)) && (which & std::ios_base::in))
		{
			m_BytesRead = static_cast<std::streamsize>(res);
		}
		return res;
	}

	std::streamsize showmanyc() override
	{
		return m_Inner->in_avail();
	}

private:
	void AdvanceBytes(std::streamsize count)
	{
		m_BytesRead += count;
		m_SinceLastReport += count;

		constexpr std::streamsize kReportInterval = 256 * 1024;
		if (m_SinceLastReport >= kReportInterval)
		{
			m_SinceLastReport = 0;
			if (m_CancelToken && m_CancelToken->load(std::memory_order_relaxed))
				throw CancelledException();

			if (m_OnProgress && m_TotalBytes > 0)
			{
				float frac = std::clamp(static_cast<float>(m_BytesRead) / static_cast<float>(m_TotalBytes), 0.0f, 1.0f);
				m_OnProgress(m_BaseProgress + m_ProgressSpan * frac, m_Stage);
			}
		}
	}

	std::streambuf* m_Inner;
	std::streamsize m_TotalBytes = 0;
	std::streamsize m_BytesRead = 0;
	std::streamsize m_SinceLastReport = 0;
	float m_BaseProgress = 0.0f;
	float m_ProgressSpan = 0.0f;
	const PLYLoader::ProgressCallback& m_OnProgress;
	std::string m_Stage;
	const std::atomic<bool>* m_CancelToken = nullptr;
};

float ReadFloatValue(tinyply::PlyData& data, size_t idx)
{
	const uint8_t* ptr = data.buffer.get();
	switch (data.t)
	{
	case tinyply::Type::FLOAT32: return reinterpret_cast<const float*>(ptr)[idx];
	case tinyply::Type::FLOAT64: return static_cast<float>(reinterpret_cast<const double*>(ptr)[idx]);
	case tinyply::Type::UINT8:   return static_cast<float>(reinterpret_cast<const uint8_t*>(ptr)[idx]);
	case tinyply::Type::INT8:    return static_cast<float>(reinterpret_cast<const int8_t*>(ptr)[idx]);
	case tinyply::Type::UINT16:  return static_cast<float>(reinterpret_cast<const uint16_t*>(ptr)[idx]);
	case tinyply::Type::INT16:   return static_cast<float>(reinterpret_cast<const int16_t*>(ptr)[idx]);
	case tinyply::Type::UINT32:  return static_cast<float>(reinterpret_cast<const uint32_t*>(ptr)[idx]);
	case tinyply::Type::INT32:   return static_cast<float>(reinterpret_cast<const int32_t*>(ptr)[idx]);
	default: return 0.0f;
	}
}

float SanitizeFinite(float v, float fallback)
{
	return std::isfinite(v) ? v : fallback;
}

} // namespace

bool PLYLoader::PeekHeaderInfo(const std::string& path, size_t& outVertexCount, int& outShDegree)
{
	outVertexCount = 0;
	outShDegree = 0;

	std::ifstream ifs(path, std::ios::binary);
	if (!ifs.is_open())
		return false;

	std::string line;
	if (!std::getline(ifs, line))
		return false;
	if (line.rfind("ply", 0) != 0)
		return false;

	int maxRestIdx = -1;
	while (std::getline(ifs, line))
	{
		if (!line.empty() && line.back() == '\r')
			line.pop_back();
		if (line == "end_header")
			break;

		std::istringstream iss(line);
		std::string tok;
		iss >> tok;
		if (tok == "element")
		{
			std::string elemName;
			size_t count = 0;
			if ((iss >> elemName >> count) && elemName == "vertex")
				outVertexCount = count;
		}
		else if (tok == "property")
		{
			std::string typeName;
			std::string propName;
			if ((iss >> typeName >> propName) && propName.rfind("f_rest_", 0) == 0)
			{
				try
				{
					const int idx = std::stoi(propName.substr(7));
					if (idx > maxRestIdx)
						maxRestIdx = idx;
				}
				catch (...)
				{
				}
			}
		}
	}

	const int restCount = maxRestIdx + 1;
	if (restCount >= 45)
		outShDegree = 3;
	else if (restCount >= 24)
		outShDegree = 2;
	else if (restCount >= 9)
		outShDegree = 1;
	else
		outShDegree = 0;

	return outVertexCount > 0;
}

GaussianScene PLYLoader::LoadGaussianData(
	const std::string& path,
	const ProgressCallback& onProgress,
	const std::atomic<bool>* cancelToken)
{
	auto checkCancel = [&]()
	{
		if (cancelToken && cancelToken->load(std::memory_order_relaxed))
			throw CancelledException();
	};

	auto report = [&](float progress, const std::string& stage)
	{
		checkCancel();
		if (onProgress)
			onProgress(std::clamp(progress, 0.0f, 1.0f), stage);
	};

	report(0.01f, "Opening PLY file...");

	std::ifstream ss(path, std::ios::binary | std::ios::ate);
	if (ss.fail())
	{
		throw std::runtime_error("Cant open file: " + path);
	}

	const std::streamsize totalFileBytes = ss.tellg();
	ss.seekg(0, std::ios::beg);

	report(0.03f, "Parsing PLY header...");

	tinyply::PlyFile file;
	file.parse_header(ss);

	std::shared_ptr<tinyply::PlyData> pos, scale, rot, opacity, f_dc, f_rest, rgb;

	pos = file.request_properties_from_element("vertex", { "x", "y", "z" });

	try
	{
		scale = file.request_properties_from_element("vertex", { "scale_0", "scale_1", "scale_2" });
	}
	catch (const std::exception&)
	{
		scale.reset();
	}

	try
	{
		rot = file.request_properties_from_element("vertex", { "rot_0", "rot_1", "rot_2", "rot_3" });
	}
	catch (const std::exception&)
	{
		rot.reset();
	}

	bool isLinearOpacity = false;
	try
	{
		opacity = file.request_properties_from_element("vertex", { "opacity" });
	}
	catch (const std::exception&)
	{
		try
		{
			opacity = file.request_properties_from_element("vertex", { "opacity_linear" });
			isLinearOpacity = true;
		}
		catch (const std::exception&)
		{
			try
			{
				opacity = file.request_properties_from_element("vertex", { "alpha" });
				isLinearOpacity = true;
			}
			catch (const std::exception&)
			{
				opacity.reset();
			}
		}
	}

	bool hasRgbColor = false;
	try
	{
		f_dc = file.request_properties_from_element("vertex", { "f_dc_0", "f_dc_1", "f_dc_2" });
	}
	catch (const std::exception&)
	{
		f_dc.reset();
		try
		{
			rgb = file.request_properties_from_element("vertex", { "red", "green", "blue" });
			hasRgbColor = true;
		}
		catch (const std::exception&)
		{
			rgb.reset();
		}
	}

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

	report(0.05f, "Reading PLY data...");
	{
		ProgressStreamBuf progressBuf(
			ss.rdbuf(),
			totalFileBytes,
			0.05f,
			0.45f,
			onProgress,
			"Reading PLY data...",
			cancelToken);
		std::istream progressStream(&progressBuf);
		file.read(progressStream);
	}
	checkCancel();

	const size_t count = pos->count;
	const bool posF32 = (pos->t == tinyply::Type::FLOAT32);
	const bool scaleF32 = (scale && scale->t == tinyply::Type::FLOAT32);
	const bool rotF32 = (rot && rot->t == tinyply::Type::FLOAT32);
	const bool opacF32 = (opacity && opacity->t == tinyply::Type::FLOAT32);
	const bool dcF32 = (f_dc && f_dc->t == tinyply::Type::FLOAT32);

	const float* p_pos = posF32 ? reinterpret_cast<const float*>(pos->buffer.get()) : nullptr;
	const float* p_scale = scaleF32 ? reinterpret_cast<const float*>(scale->buffer.get()) : nullptr;
	const float* p_rot = rotF32 ? reinterpret_cast<const float*>(rot->buffer.get()) : nullptr;
	const float* p_opac = opacF32 ? reinterpret_cast<const float*>(opacity->buffer.get()) : nullptr;
	const float* p_dc = dcF32 ? reinterpret_cast<const float*>(f_dc->buffer.get()) : nullptr;

	constexpr float SH_C0 = 0.28209479177387814f;
	GaussianScene scene;
	scene.shDegree = shDegree;
	scene.gaussians.resize(count);
	scene.sh.resize(count);

	const bool hasRest = (restPerChannel > 0 && f_rest);
	const float gaussianBase = 0.50f;
	const float gaussianSpan = hasRest ? 0.30f : 0.45f;
	constexpr size_t kReportStride = 4096;

	report(gaussianBase, "Processing Gaussians...");

	for (size_t i = 0; i < count; ++i)
	{
		if ((i & (kReportStride - 1)) == 0 && count > 0)
		{
			float frac = static_cast<float>(i) / static_cast<float>(count);
			report(gaussianBase + gaussianSpan * frac, "Processing Gaussians...");
		}

		Gaussian& g = scene.gaussians[i];

		const float px = posF32 ? p_pos[i * 3 + 0] : ReadFloatValue(*pos, i * 3 + 0);
		const float py = posF32 ? p_pos[i * 3 + 1] : ReadFloatValue(*pos, i * 3 + 1);
		const float pz = posF32 ? p_pos[i * 3 + 2] : ReadFloatValue(*pos, i * 3 + 2);
		g.pos[0] = SanitizeFinite(px, 0.0f);
		g.pos[1] = SanitizeFinite(py, 0.0f);
		g.pos[2] = SanitizeFinite(pz, 0.0f);

		float sx = 0.01f;
		float sy = 0.01f;
		float sz = 0.01f;
		if (scale)
		{
			const float lsx = scaleF32 ? p_scale[i * 3 + 0] : ReadFloatValue(*scale, i * 3 + 0);
			const float lsy = scaleF32 ? p_scale[i * 3 + 1] : ReadFloatValue(*scale, i * 3 + 1);
			const float lsz = scaleF32 ? p_scale[i * 3 + 2] : ReadFloatValue(*scale, i * 3 + 2);
			sx = SanitizeFinite(std::exp(lsx), 0.01f);
			sy = SanitizeFinite(std::exp(lsy), 0.01f);
			sz = SanitizeFinite(std::exp(lsz), 0.01f);
		}

		float qw = 1.0f;
		float qx = 0.0f;
		float qy = 0.0f;
		float qz = 0.0f;
		if (rot)
		{
			qw = SanitizeFinite(rotF32 ? p_rot[i * 4 + 0] : ReadFloatValue(*rot, i * 4 + 0), 1.0f);
			qx = SanitizeFinite(rotF32 ? p_rot[i * 4 + 1] : ReadFloatValue(*rot, i * 4 + 1), 0.0f);
			qy = SanitizeFinite(rotF32 ? p_rot[i * 4 + 2] : ReadFloatValue(*rot, i * 4 + 2), 0.0f);
			qz = SanitizeFinite(rotF32 ? p_rot[i * 4 + 3] : ReadFloatValue(*rot, i * 4 + 3), 0.0f);
			float len = std::sqrt(qw * qw + qx * qx + qy * qy + qz * qz);
			if (len > 1e-8f)
			{
				float inv_len = 1.0f / len;
				qw *= inv_len;
				qx *= inv_len;
				qy *= inv_len;
				qz *= inv_len;
			}
			else
			{
				qw = 1.0f;
				qx = 0.0f;
				qy = 0.0f;
				qz = 0.0f;
			}
		}

		if (qw < 0.0f)
		{
			qw = -qw;
			qx = -qx;
			qy = -qy;
			qz = -qz;
		}

		float opac = 1.0f;
		if (opacity)
		{
			const float rawOp = SanitizeFinite(opacF32 ? p_opac[i] : ReadFloatValue(*opacity, i), isLinearOpacity ? 1.0f : 0.0f);
			if (isLinearOpacity)
			{
				const float normOp = (opacity->t == tinyply::Type::UINT8) ? (rawOp / 255.0f) : rawOp;
				opac = std::clamp(normOp, 0.0f, 1.0f);
			}
			else
			{
				opac = 1.0f / (1.0f + std::exp(-rawOp));
			}
		}

		float cr = 0.8f;
		float cg = 0.8f;
		float cb = 0.8f;
		if (f_dc)
		{
			const float dr = SanitizeFinite(dcF32 ? p_dc[i * 3 + 0] : ReadFloatValue(*f_dc, i * 3 + 0), 0.0f);
			const float dg = SanitizeFinite(dcF32 ? p_dc[i * 3 + 1] : ReadFloatValue(*f_dc, i * 3 + 1), 0.0f);
			const float db = SanitizeFinite(dcF32 ? p_dc[i * 3 + 2] : ReadFloatValue(*f_dc, i * 3 + 2), 0.0f);
			cr = 0.5f + SH_C0 * dr;
			cg = 0.5f + SH_C0 * dg;
			cb = 0.5f + SH_C0 * db;
		}
		else if (hasRgbColor && rgb)
		{
			const float scaleRgb = (rgb->t == tinyply::Type::UINT8) ? (1.0f / 255.0f) : 1.0f;
			cr = std::clamp(SanitizeFinite(ReadFloatValue(*rgb, i * 3 + 0) * scaleRgb, 0.8f), 0.0f, 1.0f);
			cg = std::clamp(SanitizeFinite(ReadFloatValue(*rgb, i * 3 + 1) * scaleRgb, 0.8f), 0.0f, 1.0f);
			cb = std::clamp(SanitizeFinite(ReadFloatValue(*rgb, i * 3 + 2) * scaleRgb, 0.8f), 0.0f, 1.0f);
		}

		g.scaleXY = glm::packHalf2x16(glm::vec2(sx, sy));
		g.scaleZ_opacity = glm::packHalf2x16(glm::vec2(sz, opac));
		g.rotXY = glm::packHalf2x16(glm::vec2(qx, qy));
		g.rotZ_colorR = glm::packHalf2x16(glm::vec2(qz, cr));
		g.colorGB = glm::packHalf2x16(glm::vec2(cg, cb));
	}

	if (hasRest)
	{
		report(0.80f, "Packing Spherical Harmonics...");
		const bool restF32 = (f_rest->t == tinyply::Type::FLOAT32);
		const float* p_rest = restF32 ? reinterpret_cast<const float*>(f_rest->buffer.get()) : nullptr;
		const size_t restStride = static_cast<size_t>(restPerChannel) * 3;
		for (size_t i = 0; i < count; ++i)
		{
			if ((i & (kReportStride - 1)) == 0 && count > 0)
			{
				float frac = static_cast<float>(i) / static_cast<float>(count);
				report(0.80f + 0.15f * frac, "Packing Spherical Harmonics...");
			}

			const size_t baseIdx = i * restStride;
			float tmp[46] = {};
			for (int j = 0; j < restPerChannel; ++j)
			{
				tmp[j * 3 + 0] = SanitizeFinite(restF32 ? p_rest[baseIdx + j] : ReadFloatValue(*f_rest, baseIdx + j), 0.0f);
				tmp[j * 3 + 1] = SanitizeFinite(restF32 ? p_rest[baseIdx + restPerChannel + j] : ReadFloatValue(*f_rest, baseIdx + restPerChannel + j), 0.0f);
				tmp[j * 3 + 2] = SanitizeFinite(restF32 ? p_rest[baseIdx + restPerChannel * 2 + j] : ReadFloatValue(*f_rest, baseIdx + restPerChannel * 2 + j), 0.0f);
			}
			for (int k = 0; k < 23; ++k)
			{
				scene.sh[i].c[k] = glm::packHalf2x16(glm::vec2(tmp[k * 2], tmp[k * 2 + 1]));
			}
		}
	}

	report(0.95f, "Uploading to GPU...");
	return scene;
}

ExportStats PLYLoader::SaveGaussianData(
	const std::string& path,
	const GaussianScene& scene,
	const std::vector<uint32_t>* states,
	const ProgressCallback& onProgress,
	const std::atomic<bool>* cancelToken,
	const ExportOptions& options)
{
	auto checkCancel = [&]()
	{
		if (cancelToken && cancelToken->load(std::memory_order_relaxed))
			throw CancelledException();
	};

	auto report = [&](float progress, const std::string& stage)
	{
		checkCancel();
		if (onProgress)
			onProgress(std::clamp(progress, 0.0f, 1.0f), stage);
	};

	report(0.01f, "Preparing PLY export...");

	ExportStats stats;
	stats.totalCount = scene.gaussians.size();
	for (size_t i = 0; i < stats.totalCount; ++i)
	{
		const bool deleted = states && i < states->size() && ((*states)[i] & gs::editor::StateDeleted) != 0;
		const auto& gp = scene.gaussians[i].pos;
		const bool croppedOut = !options.crop.Contains(glm::vec3(gp[0], gp[1], gp[2]));
		if (deleted || croppedOut)
			++stats.skippedDeleted;
		else
			++stats.exportedCount;
	}

	if (stats.exportedCount == 0)
		throw std::runtime_error("Cannot export PLY: no remaining gaussians.");

	float uniformScale = 1.0f;
	glm::quat modelQuat(1.0f, 0.0f, 0.0f, 0.0f);
	if (options.applyTransform)
	{
		const glm::vec3 c0(options.modelTransform[0]);
		const glm::vec3 c1(options.modelTransform[1]);
		const glm::vec3 c2(options.modelTransform[2]);
		uniformScale = std::max(1e-6f, glm::length(c0));
		const float s1 = std::max(1e-6f, glm::length(c1));
		const float s2 = std::max(1e-6f, glm::length(c2));
		const glm::mat3 rotMat(c0 / uniformScale, c1 / s1, c2 / s2);
		modelQuat = glm::normalize(glm::quat_cast(rotMat));
	}

	int restPerChannel = 0;
	if (scene.sh.size() >= scene.gaussians.size())
	{
		if (scene.shDegree == 3)
			restPerChannel = 15;
		else if (scene.shDegree == 2)
			restPerChannel = 8;
		else if (scene.shDegree == 1)
			restPerChannel = 3;
	}

	const std::filesystem::path destPath(path);
	const std::filesystem::path tmpPath(path + ".tmp");

	auto cleanupTmp = [&]()
	{
		std::error_code ec;
		std::filesystem::remove(tmpPath, ec);
	};

	try
	{
		std::ofstream ofs(tmpPath, std::ios::binary | std::ios::trunc);
		if (!ofs.is_open())
			throw std::runtime_error("Failed to open output file: " + path);

		ofs << "ply\n";
		ofs << "format binary_little_endian 1.0\n";
		ofs << "element vertex " << stats.exportedCount << "\n";
		ofs << "property float x\n";
		ofs << "property float y\n";
		ofs << "property float z\n";
		ofs << "property float f_dc_0\n";
		ofs << "property float f_dc_1\n";
		ofs << "property float f_dc_2\n";
		for (int i = 0; i < restPerChannel * 3; ++i)
			ofs << "property float f_rest_" << i << "\n";
		ofs << "property float opacity\n";
		ofs << "property float scale_0\n";
		ofs << "property float scale_1\n";
		ofs << "property float scale_2\n";
		ofs << "property float rot_0\n";
		ofs << "property float rot_1\n";
		ofs << "property float rot_2\n";
		ofs << "property float rot_3\n";
		ofs << "end_header\n";

		if (!ofs.good())
			throw std::runtime_error("Failed to write PLY header: " + path);

		constexpr float SH_C0 = 0.28209479177387814f;
		constexpr size_t kChunkSize = 4096;
		const size_t floatsPerVertex = static_cast<size_t>(3 + 3 + restPerChannel * 3 + 1 + 3 + 4);
		std::vector<float> chunk(kChunkSize * floatsPerVertex);
		size_t chunkCount = 0;
		size_t writtenCount = 0;

		auto flushChunk = [&]()
		{
			if (chunkCount == 0)
				return;
			ofs.write(reinterpret_cast<const char*>(chunk.data()), static_cast<std::streamsize>(chunkCount * floatsPerVertex * sizeof(float)));
			if (!ofs.good())
				throw std::runtime_error("Failed to write PLY vertex data: " + path);
			chunkCount = 0;
		};

		report(0.05f, "Writing PLY data...");

		for (size_t i = 0; i < stats.totalCount; ++i)
		{
			const bool deleted = states && i < states->size() && ((*states)[i] & gs::editor::StateDeleted) != 0;
			const Gaussian& g = scene.gaussians[i];
			const glm::vec3 rawPos(g.pos[0], g.pos[1], g.pos[2]);
			if (deleted || !options.crop.Contains(rawPos))
				continue;

			float* dst = chunk.data() + chunkCount * floatsPerVertex;

			glm::vec3 outPos = rawPos;
			if (options.applyTransform)
				outPos = glm::vec3(options.modelTransform * glm::vec4(rawPos, 1.0f));

			dst[0] = outPos.x;
			dst[1] = outPos.y;
			dst[2] = outPos.z;

			const glm::vec2 scaleXY = glm::unpackHalf2x16(g.scaleXY);
			const glm::vec2 scaleZOpac = glm::unpackHalf2x16(g.scaleZ_opacity);
			const glm::vec2 rotXY = glm::unpackHalf2x16(g.rotXY);
			const glm::vec2 rotZColorR = glm::unpackHalf2x16(g.rotZ_colorR);
			const glm::vec2 colorGB = glm::unpackHalf2x16(g.colorGB);

			float sx = scaleXY.x;
			float sy = scaleXY.y;
			float sz = scaleZOpac.x;
			const float opac = scaleZOpac.y;
			float qx = rotXY.x;
			float qy = rotXY.y;
			float qz = rotZColorR.x;
			const float cr = rotZColorR.y;
			const float cg = colorGB.x;
			const float cb = colorGB.y;

			if (options.applyTransform)
			{
				sx *= uniformScale;
				sy *= uniformScale;
				sz *= uniformScale;
			}

			size_t offset = 3;
			dst[offset++] = (cr - 0.5f) / SH_C0;
			dst[offset++] = (cg - 0.5f) / SH_C0;
			dst[offset++] = (cb - 0.5f) / SH_C0;

			if (restPerChannel > 0)
			{
				const SHData& sh = scene.sh[i];
				float tmp[46] = {};
				for (int k = 0; k < 23; ++k)
				{
					const glm::vec2 v = glm::unpackHalf2x16(sh.c[k]);
					tmp[k * 2 + 0] = v.x;
					tmp[k * 2 + 1] = v.y;
				}
				for (int ch = 0; ch < 3; ++ch)
				{
					for (int j = 0; j < restPerChannel; ++j)
						dst[offset++] = tmp[j * 3 + ch];
				}
			}

			const float p = std::clamp(opac, 1e-6f, 1.0f - 1e-6f);
			dst[offset++] = std::log(p / (1.0f - p));

			dst[offset++] = std::log(std::max(sx, 1e-8f));
			dst[offset++] = std::log(std::max(sy, 1e-8f));
			dst[offset++] = std::log(std::max(sz, 1e-8f));

			float qw = std::sqrt(std::max(0.0f, 1.0f - qx * qx - qy * qy - qz * qz));
			if (options.applyTransform)
			{
				glm::quat qFinal = glm::normalize(modelQuat * glm::quat(qw, qx, qy, qz));
				if (qFinal.w < 0.0f)
					qFinal = -qFinal;
				qw = qFinal.w;
				qx = qFinal.x;
				qy = qFinal.y;
				qz = qFinal.z;
			}
			dst[offset++] = qw;
			dst[offset++] = qx;
			dst[offset++] = qy;
			dst[offset++] = qz;

			++chunkCount;
			++writtenCount;

			if (chunkCount == kChunkSize)
			{
				flushChunk();
				const float frac = static_cast<float>(writtenCount) / static_cast<float>(stats.exportedCount);
				report(0.05f + 0.90f * frac, "Writing PLY data...");
			}
		}

		flushChunk();
		ofs.flush();
		if (!ofs.good())
			throw std::runtime_error("Failed to flush PLY output file: " + path);
		ofs.close();

		std::error_code ec;
		std::filesystem::remove(destPath, ec);
		ec.clear();
		std::filesystem::rename(tmpPath, destPath, ec);
		if (ec)
			throw std::runtime_error("Failed to finalize PLY output file: " + ec.message());
	}
	catch (...)
	{
		cleanupTmp();
		throw;
	}

	report(1.0f, "Export complete");
	return stats;
}
