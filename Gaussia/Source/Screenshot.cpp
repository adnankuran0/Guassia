#include "Screenshot.h"
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

namespace gs {

namespace {

uint32_t Crc32(const uint8_t* data, size_t len)
{
    static uint32_t table[256];
    static bool initialized = false;
    if (!initialized)
    {
        for (uint32_t i = 0; i < 256; ++i)
        {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k)
                c = (c & 1u) ? (0xEDB88320u ^ (c >> 1u)) : (c >> 1u);
            table[i] = c;
        }
        initialized = true;
    }

    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i)
        c = table[(c ^ data[i]) & 0xFFu] ^ (c >> 8u);
    return c ^ 0xFFFFFFFFu;
}

uint32_t Adler32(const uint8_t* data, size_t len)
{
    uint32_t a = 1;
    uint32_t b = 0;
    for (size_t i = 0; i < len; ++i)
    {
        a = (a + data[i]) % 65521u;
        b = (b + a) % 65521u;
    }
    return (b << 16u) | a;
}

void WriteBE32(std::ostream& os, uint32_t v)
{
    const uint8_t bytes[4] = {
        static_cast<uint8_t>((v >> 24u) & 0xFFu),
        static_cast<uint8_t>((v >> 16u) & 0xFFu),
        static_cast<uint8_t>((v >> 8u) & 0xFFu),
        static_cast<uint8_t>(v & 0xFFu)
    };
    os.write(reinterpret_cast<const char*>(bytes), 4);
}

void WriteChunk(std::ostream& os, const char type[4], const uint8_t* data, size_t len)
{
    WriteBE32(os, static_cast<uint32_t>(len));
    std::vector<uint8_t> crcBuf(4 + len);
    std::memcpy(crcBuf.data(), type, 4);
    if (len > 0)
        std::memcpy(crcBuf.data() + 4, data, len);
    os.write(type, 4);
    if (len > 0)
        os.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(len));
    WriteBE32(os, Crc32(crcBuf.data(), crcBuf.size()));
}

} // namespace

bool SaveTextureAsPNG(
    nvrhi::IDevice* device,
    nvrhi::ITexture* texture,
    uint32_t width,
    uint32_t height,
    const std::string& path,
    std::string& outError)
{
    outError.clear();
    if (!device || !texture || width == 0 || height == 0)
    {
        outError = "Invalid texture or dimensions for screenshot.";
        return false;
    }

    nvrhi::TextureDesc desc = texture->getDesc();
    desc.width = width;
    desc.height = height;
    desc.isRenderTarget = false;
    desc.isUAV = false;

    nvrhi::StagingTextureHandle staging = device->createStagingTexture(desc, nvrhi::CpuAccessMode::Read);
    if (!staging)
    {
        outError = "Failed to create staging texture for screenshot.";
        return false;
    }

    nvrhi::CommandListHandle cmd = device->createCommandList();
    cmd->open();
    cmd->copyTexture(staging, nvrhi::TextureSlice(), texture, nvrhi::TextureSlice());
    cmd->close();
    device->executeCommandList(cmd);
    device->waitForIdle();

    size_t rowPitch = 0;
    void* mapped = device->mapStagingTexture(staging, nvrhi::TextureSlice(), nvrhi::CpuAccessMode::Read, &rowPitch);
    if (!mapped)
    {
        outError = "Failed to map staging texture for screenshot.";
        return false;
    }

    const size_t rawRowBytes = static_cast<size_t>(width) * 4;
    const size_t scanlineBytes = 1 + rawRowBytes;
    std::vector<uint8_t> raw(scanlineBytes * static_cast<size_t>(height));
    const uint8_t* srcBase = static_cast<const uint8_t*>(mapped);
    for (uint32_t y = 0; y < height; ++y)
    {
        uint8_t* dst = raw.data() + static_cast<size_t>(y) * scanlineBytes;
        dst[0] = 0; // filter: None
        const uint8_t* src = srcBase + static_cast<size_t>(y) * rowPitch;
        std::memcpy(dst + 1, src, rawRowBytes);
        // Force opaque alpha so screenshots don't look transparent in viewers
        for (uint32_t x = 0; x < width; ++x)
            dst[1 + x * 4 + 3] = 255;
    }
    device->unmapStagingTexture(staging);

    // Build stored-block zlib stream
    std::vector<uint8_t> zlib;
    zlib.reserve(2 + raw.size() + (raw.size() / 65535 + 1) * 5 + 4);
    zlib.push_back(0x78); // CMF
    zlib.push_back(0x01); // FLG (no dict, fastest)

    size_t offset = 0;
    while (offset < raw.size())
    {
        const size_t chunkLen = std::min<size_t>(65535, raw.size() - offset);
        const bool isFinal = (offset + chunkLen == raw.size());
        const uint16_t len16 = static_cast<uint16_t>(chunkLen);
        const uint16_t nlen16 = static_cast<uint16_t>(~len16);

        zlib.push_back(isFinal ? 0x01 : 0x00);
        zlib.push_back(static_cast<uint8_t>(len16 & 0xFFu));
        zlib.push_back(static_cast<uint8_t>((len16 >> 8u) & 0xFFu));
        zlib.push_back(static_cast<uint8_t>(nlen16 & 0xFFu));
        zlib.push_back(static_cast<uint8_t>((nlen16 >> 8u) & 0xFFu));
        zlib.insert(zlib.end(), raw.begin() + static_cast<ptrdiff_t>(offset), raw.begin() + static_cast<ptrdiff_t>(offset + chunkLen));
        offset += chunkLen;
    }

    const uint32_t adler = Adler32(raw.data(), raw.size());
    zlib.push_back(static_cast<uint8_t>((adler >> 24u) & 0xFFu));
    zlib.push_back(static_cast<uint8_t>((adler >> 16u) & 0xFFu));
    zlib.push_back(static_cast<uint8_t>((adler >> 8u) & 0xFFu));
    zlib.push_back(static_cast<uint8_t>(adler & 0xFFu));

    const std::filesystem::path destPath(path);
    const std::filesystem::path tmpPath(path + ".tmp");

    auto cleanupTmp = [&]()
    {
        std::error_code ec;
        std::filesystem::remove(tmpPath, ec);
    };

    std::ofstream ofs(tmpPath, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open())
    {
        outError = "Failed to open screenshot file: " + path;
        return false;
    }

    const uint8_t signature[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    ofs.write(reinterpret_cast<const char*>(signature), 8);

    uint8_t ihdr[13] = {};
    ihdr[0] = static_cast<uint8_t>((width >> 24u) & 0xFFu);
    ihdr[1] = static_cast<uint8_t>((width >> 16u) & 0xFFu);
    ihdr[2] = static_cast<uint8_t>((width >> 8u) & 0xFFu);
    ihdr[3] = static_cast<uint8_t>(width & 0xFFu);
    ihdr[4] = static_cast<uint8_t>((height >> 24u) & 0xFFu);
    ihdr[5] = static_cast<uint8_t>((height >> 16u) & 0xFFu);
    ihdr[6] = static_cast<uint8_t>((height >> 8u) & 0xFFu);
    ihdr[7] = static_cast<uint8_t>(height & 0xFFu);
    ihdr[8] = 8; // bit depth
    ihdr[9] = 6; // RGBA
    ihdr[10] = 0; // compression
    ihdr[11] = 0; // filter
    ihdr[12] = 0; // interlace
    WriteChunk(ofs, "IHDR", ihdr, sizeof(ihdr));
    WriteChunk(ofs, "IDAT", zlib.data(), zlib.size());
    WriteChunk(ofs, "IEND", nullptr, 0);

    ofs.flush();
    if (!ofs.good())
    {
        ofs.close();
        cleanupTmp();
        outError = "Failed to write screenshot PNG data.";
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
        outError = "Failed to finalize screenshot file: " + ec.message();
        return false;
    }
    return true;
}

} // namespace gs
