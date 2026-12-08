#include "audio/AudioLoader.hpp"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
namespace starta {
namespace {
std::uint16_t readU16Le(const std::uint8_t *p) {
    return std::uint16_t(p[0]) | (std::uint16_t(p[1]) << 8);
}
std::uint32_t readU32Le(const std::uint8_t *p) {
    return std::uint32_t(p[0]) | (std::uint32_t(p[1]) << 8) | (std::uint32_t(p[2]) << 16) |
           (std::uint32_t(p[3]) << 24);
}
std::int16_t readI16Le(const std::uint8_t *p) { return static_cast<std::int16_t>(readU16Le(p)); }
std::int32_t readI32Le(const std::uint8_t *p) { return static_cast<std::int32_t>(readU32Le(p)); }

std::string toLower(std::string s) {
    for (char &c : s)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
} // namespace

LoadResult<AudioClipPtr> AudioLoader::load(const std::filesystem::path &path) {
    std::string ext = toLower(path.extension().string());
    if (ext == ".wav" || ext == ".wave")
        return loadWav(path);
    return LoadResult<AudioClipPtr>::failure("AudioLoader: unsupported audio format '" + ext +
                                             "' (supported: .wav)");
}

LoadResult<AudioClipPtr> AudioLoader::loadWav(const std::filesystem::path &path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in)
        return LoadResult<AudioClipPtr>::failure("AudioLoader: cannot open '" + path.string() +
                                                 "'");
    auto sz = in.tellg();
    if (sz <= 0)
        return LoadResult<AudioClipPtr>::failure("AudioLoader: empty WAV file '" + path.string() +
                                                 "'");
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(sz));
    in.seekg(0);
    if (!in.read(reinterpret_cast<char *>(bytes.data()), sz))
        return LoadResult<AudioClipPtr>::failure("AudioLoader: failed reading '" + path.string() +
                                                 "'");
    return loadWavMemory(bytes);
}

LoadResult<AudioClipPtr> AudioLoader::loadWavMemory(std::span<const std::uint8_t> bytes) {
    if (bytes.size() < 44)
        return LoadResult<AudioClipPtr>::failure("AudioLoader: WAV buffer too small");
    if (std::memcmp(bytes.data(), "RIFF", 4) != 0 || std::memcmp(bytes.data() + 8, "WAVE", 4) != 0)
        return LoadResult<AudioClipPtr>::failure("AudioLoader: invalid RIFF/WAVE header");

    bool hasFmt = false;
    std::uint16_t audioFormat = 0;
    std::uint16_t numChannels = 0;
    std::uint32_t sampleRate = 0;
    std::uint16_t bitsPerSample = 0;
    const std::uint8_t *dataPtr = nullptr;
    std::size_t dataBytes = 0;

    std::size_t off = 12;
    while (off + 8 <= bytes.size()) {
        const std::uint8_t *hdr = bytes.data() + off;
        std::uint32_t chunkSize = readU32Le(hdr + 4);
        off += 8;
        if (off + chunkSize > bytes.size()) {
            // Allow a slightly truncated final data chunk if RIFF length was padded, else fail.
            if (std::memcmp(hdr, "data", 4) == 0 && off < bytes.size())
                chunkSize = std::uint32_t(bytes.size() - off);
            else
                return LoadResult<AudioClipPtr>::failure("AudioLoader: WAV chunk exceeds file size");
        }
        if (std::memcmp(hdr, "fmt ", 4) == 0) {
            if (chunkSize < 16)
                return LoadResult<AudioClipPtr>::failure("AudioLoader: malformed WAV fmt chunk");
            const std::uint8_t *f = bytes.data() + off;
            audioFormat = readU16Le(f + 0);
            numChannels = readU16Le(f + 2);
            sampleRate = readU32Le(f + 4);
            bitsPerSample = readU16Le(f + 14);
            // WAVE_FORMAT_EXTENSIBLE (0xFFFE): read real SubFormat GUID first 2 bytes at offset 24
            if (audioFormat == 0xFFFEu && chunkSize >= 40)
                audioFormat = readU16Le(f + 24);
            hasFmt = true;
        } else if (std::memcmp(hdr, "data", 4) == 0) {
            dataPtr = bytes.data() + off;
            dataBytes = chunkSize;
        }
        off += chunkSize + (chunkSize & 1u); // RIFF chunks are word-aligned
    }

    if (!hasFmt || !dataPtr || dataBytes == 0)
        return LoadResult<AudioClipPtr>::failure("AudioLoader: WAV missing fmt or data chunk");
    if (sampleRate < 4000 || sampleRate > 384000)
        return LoadResult<AudioClipPtr>::failure("AudioLoader: unsupported WAV sample rate");
    if (numChannels == 0 || numChannels > 8)
        return LoadResult<AudioClipPtr>::failure("AudioLoader: unsupported WAV channel count");

    const std::size_t bytesPerSample = bitsPerSample / 8;
    const bool isPcm = (audioFormat == 1) && (bitsPerSample == 8 || bitsPerSample == 16 ||
                                              bitsPerSample == 24 || bitsPerSample == 32);
    const bool isFloat = (audioFormat == 3) && (bitsPerSample == 32);
    if (!isPcm && !isFloat)
        return LoadResult<AudioClipPtr>::failure(
            "AudioLoader: unsupported WAV encoding (supported: 8/16/24/32-bit PCM & 32-bit float)");

    const std::size_t frameStride = bytesPerSample * numChannels;
    if (frameStride == 0)
        return LoadResult<AudioClipPtr>::failure("AudioLoader: invalid WAV frame stride");
    const std::size_t frameCount = dataBytes / frameStride;
    if (frameCount == 0)
        return LoadResult<AudioClipPtr>::failure("AudioLoader: WAV contains zero audio frames");

    auto clip = std::make_shared<AudioClip>();
    clip->sampleRate = sampleRate;
    // Downmix >2 channels cleanly to stereo; keep mono (1) and stereo (2) exact.
    clip->channels = numChannels == 1 ? 1 : 2;
    clip->samples.resize(frameCount * clip->channels);

    auto decodeSample = [&](const std::uint8_t *p) -> float {
        if (isFloat) {
            float v = 0.f;
            std::memcpy(&v, p, 4);
            return std::clamp(v, -1.f, 1.f);
        }
        switch (bitsPerSample) {
        case 8:
            return (float(*p) - 128.f) / 128.f;
        case 16:
            return float(readI16Le(p)) / 32768.f;
        case 24: {
            std::int32_t s = (std::int32_t(p[0]) << 8) | (std::int32_t(p[1]) << 16) |
                             (std::int32_t(p[2]) << 24);
            return float(s >> 8) / 8388608.f;
        }
        case 32:
            return float(double(readI32Le(p)) / 2147483648.0);
        default:
            return 0.f;
        }
    };

    for (std::size_t f = 0; f < frameCount; ++f) {
        const std::uint8_t *fp = dataPtr + f * frameStride;
        if (numChannels == 1) {
            clip->samples[f] = decodeSample(fp);
        } else if (numChannels == 2) {
            clip->samples[f * 2 + 0] = decodeSample(fp);
            clip->samples[f * 2 + 1] = decodeSample(fp + bytesPerSample);
        } else {
            float l = 0.f, r = 0.f;
            for (std::uint16_t c = 0; c < numChannels; ++c) {
                float s = decodeSample(fp + c * bytesPerSample);
                if (c % 2 == 0)
                    l += s;
                else
                    r += s;
            }
            float norm = 2.f / float(numChannels);
            clip->samples[f * 2 + 0] = std::clamp(l * norm, -1.f, 1.f);
            clip->samples[f * 2 + 1] = std::clamp(r * norm, -1.f, 1.f);
        }
    }
    return LoadResult<AudioClipPtr>::success(std::move(clip));
}
} // namespace starta
