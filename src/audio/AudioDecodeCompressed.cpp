#include "audio/AudioDecodeCompressed.h"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <string>

// Keep vendored single-TU decoders after std headers to avoid macro leakage (e.g. stb_vorbis L/R/C).
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-value"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#endif

#define STB_VORBIS_NO_PUSHDATA_API
#include "audio/vendor/stb_vorbis.c"

#define DR_MP3_IMPLEMENTATION
#include "audio/vendor/dr_mp3.h"

#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace IKore::audio {
namespace {

template <typename SampleT>
bool encodePcm16(const SampleT* src, std::size_t frameCount, int channelCount, int rate,
                 PcmAudio& out, std::string& err) {
    if (!src || frameCount == 0u || channelCount < 1 || rate <= 0) {
        err = "decoder produced no audio";
        return false;
    }
    if (channelCount > 2) {
        err = "unsupported channel count (" + std::to_string(channelCount) + ")";
        return false;
    }
    const std::size_t sampleTotal = frameCount * static_cast<std::size_t>(channelCount);
    out.channels = channelCount;
    out.sampleRate = rate;
    out.bitsPerSample = 16;
    out.data.resize(sampleTotal * 2u);
    for (std::size_t idx = 0u; idx < sampleTotal; ++idx) {
        detail::putLe16(&out.data[idx * 2u], static_cast<std::int16_t>(src[idx]));
    }
    return true;
}

} // namespace

bool decodeOgg(const std::uint8_t* bytes, std::size_t n, PcmAudio& out, std::string& err) {
    out = {};
    if (!bytes || n == 0u) {
        err = "empty OGG input";
        return false;
    }
    if (n > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        err = "OGG input too large";
        return false;
    }

    int ch = 0;
    int rate = 0;
    short* decoded = nullptr;
    const int frames = stb_vorbis_decode_memory(bytes, static_cast<int>(n), &ch, &rate, &decoded);
    if (frames <= 0 || !decoded) {
        if (decoded) std::free(decoded);
        err = "not a decodable OGG Vorbis stream";
        return false;
    }

    const bool ok = encodePcm16(decoded, static_cast<std::size_t>(frames), ch, rate, out, err);
    std::free(decoded);
    return ok;
}

bool decodeMp3(const std::uint8_t* bytes, std::size_t n, PcmAudio& out, std::string& err) {
    out = {};
    if (!bytes || n == 0u) {
        err = "empty MP3 input";
        return false;
    }

    drmp3_config cfg{};
    drmp3_uint64 totalFrames = 0u;
    drmp3_int16* decoded =
        drmp3_open_memory_and_read_pcm_frames_s16(bytes, n, &cfg, &totalFrames, nullptr);
    if (!decoded || totalFrames == 0u) {
        if (decoded) drmp3_free(decoded, nullptr);
        err = "not a decodable MP3 stream";
        return false;
    }

    const bool ok = encodePcm16(decoded, static_cast<std::size_t>(totalFrames),
                                static_cast<int>(cfg.channels), static_cast<int>(cfg.sampleRate),
                                out, err);
    drmp3_free(decoded, nullptr);
    return ok;
}

bool decodeAudio(const std::string& filename, const std::uint8_t* bytes, std::size_t n,
                 PcmAudio& out, std::string& err) {
    switch (detectFormat(filename)) {
        case AudioFormat::Ogg:
            return decodeOgg(bytes, n, out, err);
        case AudioFormat::Mp3:
            return decodeMp3(bytes, n, out, err);
        case AudioFormat::Wav:
        case AudioFormat::Unknown:
        default:
            if (!parseWav(bytes, n, out, err)) return false;
            if (!out.valid()) {
                out = {};
                err = "invalid WAV audio";
                return false;
            }
            return true;
    }
}

} // namespace IKore::audio
