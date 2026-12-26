#include "PLYLoader.h"
#include "Editor/SplatState.h"
#define TINYPLY_IMPLEMENTATION
#include "tinyply.h"
#include <filesystem>
#include <fstream>
#include <streambuf>
#include <cmath>
#include <algorithm>
#include <stdexcept>
#include "glm/glm.hpp"
#include "glm/gtc/packing.hpp"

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

} // namespace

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

		g.pos[0] = p_pos[i * 3];
		g.pos[1] = p_pos[i * 3 + 1];
		g.pos[2] = p_pos[i * 3 + 2];

		float sx = std::exp(p_scale[i * 3]);
		float sy = std::exp(p_scale[i * 3 + 1]);
		float sz = std::exp(p_scale[i * 3 + 2]);

		float qw = p_rot[i * 4];
		float qx = p_rot[i * 4 + 1];
		float qy = p_rot[i * 4 + 2];
		float qz = p_rot[i * 4 + 3];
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

		if (qw < 0.0f)
		{
			qw = -qw;
			qx = -qx;
			qy = -qy;
			qz = -qz;
		}

		float opac = isLinearOpacity
			? std::clamp(p_opac[i], 0.0f, 1.0f)
			: 1.0f / (1.0f + std::exp(-p_opac[i]));

		float cr = 0.5f + SH_C0 * p_dc[i * 3];
		float cg = 0.5f + SH_C0 * p_dc[i * 3 + 1];
		float cb = 0.5f + SH_C0 * p_dc[i * 3 + 2];

		g.scaleXY = glm::packHalf2x16(glm::vec2(sx, sy));
		g.scaleZ_opacity = glm::packHalf2x16(glm::vec2(sz, opac));
		g.rotXY = glm::packHalf2x16(glm::vec2(qx, qy));
		g.rotZ_colorR = glm::packHalf2x16(glm::vec2(qz, cr));
		g.colorGB = glm::packHalf2x16(glm::vec2(cg, cb));
	}

	if (hasRest)
	{
		report(0.80f, "Packing Spherical Harmonics...");
		const float* p_rest = reinterpret_cast<const float*>(f_rest->buffer.get());
		const size_t restStride = static_cast<size_t>(restPerChannel) * 3;
		for (size_t i = 0; i < count; ++i)
		{
			if ((i & (kReportStride - 1)) == 0 && count > 0)
			{
				float frac = static_cast<float>(i) / static_cast<float>(count);
				report(0.80f + 0.15f * frac, "Packing Spherical Harmonics...");
			}

			const float* src = p_rest + i * restStride;
			float tmp[46] = {};
			for (int j = 0; j < restPerChannel; ++j)
			{
				tmp[j * 3 + 0] = src[j];
				tmp[j * 3 + 1] = src[restPerChannel + j];
				tmp[j * 3 + 2] = src[restPerChannel * 2 + j];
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

	report(0.01f, "Preparing PLY export...");

	ExportStats stats;
	stats.totalCount = scene.gaussians.size();
	for (size_t i = 0; i < stats.totalCount; ++i)
	{
		if (states && i < states->size() && ((*states)[i] & gs::editor::StateDeleted) != 0)
			++stats.skippedDeleted;
		else
			++stats.exportedCount;
	}

	if (stats.exportedCount == 0)
		throw std::runtime_error("Cannot export PLY: no remaining gaussians.");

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
			if (states && i < states->size() && ((*states)[i] & gs::editor::StateDeleted) != 0)
				continue;

			const Gaussian& g = scene.gaussians[i];
			float* dst = chunk.data() + chunkCount * floatsPerVertex;

			dst[0] = g.pos[0];
			dst[1] = g.pos[1];
			dst[2] = g.pos[2];

			const glm::vec2 scaleXY = glm::unpackHalf2x16(g.scaleXY);
			const glm::vec2 scaleZOpac = glm::unpackHalf2x16(g.scaleZ_opacity);
			const glm::vec2 rotXY = glm::unpackHalf2x16(g.rotXY);
			const glm::vec2 rotZColorR = glm::unpackHalf2x16(g.rotZ_colorR);
			const glm::vec2 colorGB = glm::unpackHalf2x16(g.colorGB);

			const float sx = scaleXY.x;
			const float sy = scaleXY.y;
			const float sz = scaleZOpac.x;
			const float opac = scaleZOpac.y;
			const float qx = rotXY.x;
			const float qy = rotXY.y;
			const float qz = rotZColorR.x;
			const float cr = rotZColorR.y;
			const float cg = colorGB.x;
			const float cb = colorGB.y;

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

			const float qw = std::sqrt(std::max(0.0f, 1.0f - qx * qx - qy * qy - qz * qz));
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
