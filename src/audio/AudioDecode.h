#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace IKore::audio {

// Interleaved little-endian PCM.
struct PcmAudio {
    int channels = 0;
    int sampleRate = 0;
    int bitsPerSample = 0;
    std::vector<std::uint8_t> data;

    std::size_t bytesPerFrame() const {
        if (channels <= 0 || bitsPerSample <= 0) return 0u;
        return static_cast<std::size_t>(channels) * static_cast<std::size_t>(bitsPerSample / 8);
    }

    std::size_t frameCount() const {
        const std::size_t stride = bytesPerFrame();
        return stride > 0u ? data.size() / stride : 0u;
    }

    bool valid() const {
        const bool chOk = (channels == 1 || channels == 2);
        const bool depthOk = (bitsPerSample == 8 || bitsPerSample == 16);
        return chOk && sampleRate > 0 && depthOk && !data.empty();
    }
};

namespace detail {

inline std::uint16_t le16(const std::uint8_t* ptr) {
    return static_cast<std::uint16_t>(ptr[0] | (static_cast<unsigned>(ptr[1]) << 8));
}

inline std::uint32_t le32(const std::uint8_t* ptr) {
    return static_cast<std::uint32_t>(ptr[0]) |
           (static_cast<std::uint32_t>(ptr[1]) << 8) |
           (static_cast<std::uint32_t>(ptr[2]) << 16) |
           (static_cast<std::uint32_t>(ptr[3]) << 24);
}

inline void putLe16(std::uint8_t* dst, std::int16_t sample) {
    const auto raw = static_cast<std::uint16_t>(sample);
    dst[0] = static_cast<std::uint8_t>(raw & 0xFFu);
    dst[1] = static_cast<std::uint8_t>((raw >> 8) & 0xFFu);
}

inline bool fourcc(const std::uint8_t* ptr, const char (&tag)[5]) {
    return std::memcmp(ptr, tag, 4u) == 0;
}

} // namespace detail

inline bool parseWav(const std::uint8_t* bytes, std::size_t n, PcmAudio& out, std::string& err) {
    out = {};
    if (!bytes || n < 12u || !detail::fourcc(bytes, "RIFF") || !detail::fourcc(bytes + 8, "WAVE")) {
        err = "not a RIFF/WAVE file";
        return false;
    }

    bool seenFmt = false;
    bool seenData = false;
    int ch = 0;
    int rate = 0;
    int depth = 0;
    const std::uint8_t* pcmStart = nullptr;
    std::size_t pcmLen = 0u;

    for (std::size_t off = 12u; off + 8u <= n;) {
        const std::uint8_t* hdr = bytes + off;
        const std::uint32_t chunkBytes = detail::le32(hdr + 4);
        const std::size_t body = off + 8u;

        if (detail::fourcc(hdr, "fmt ")) {
            if (chunkBytes < 16u || n - body < 16u) {
                err = "truncated fmt chunk";
                return false;
            }
            const std::uint16_t fmtTag = detail::le16(bytes + body);
            // Accept PCM (1) and WAVE_FORMAT_EXTENSIBLE (0xFFFE).
            if (fmtTag != 1u && fmtTag != 0xFFFEu) {
                err = "unsupported non-PCM WAV format";
                return false;
            }
            ch = static_cast<int>(detail::le16(bytes + body + 2));
            rate = static_cast<int>(detail::le32(bytes + body + 4));
            depth = static_cast<int>(detail::le16(bytes + body + 14));
            seenFmt = true;
        } else if (detail::fourcc(hdr, "data")) {
            pcmStart = bytes + body;
            pcmLen = std::min<std::size_t>(chunkBytes, n - body);
            seenData = true;
        }

        const std::size_t padded = static_cast<std::size_t>(chunkBytes) + (chunkBytes & 1u);
        if (padded > n - body) break;
        off = body + padded;
    }

    if (!seenFmt) {
        err = "missing fmt chunk";
        return false;
    }
    if (!seenData) {
        err = "missing data chunk";
        return false;
    }
    if (ch < 1 || ch > 2) {
        err = "unsupported channel count";
        return false;
    }
    if (depth != 8 && depth != 16) {
        err = "unsupported bit depth";
        return false;
    }

    out.channels = ch;
    out.sampleRate = rate;
    out.bitsPerSample = depth;
    out.data.assign(pcmStart, pcmStart + pcmLen);
    return true;
}

inline bool parseWav(const std::vector<std::uint8_t>& bytes, PcmAudio& out, std::string& err) {
    return parseWav(bytes.data(), bytes.size(), out, err);
}

inline PcmAudio generateTone(float freqHz, float seconds, int sampleRate = 44100, float amplitude = 0.3f) {
    const int rate = sampleRate > 0 ? sampleRate : 44100;
    const float gain = std::clamp(amplitude, 0.0f, 1.0f);
    const std::size_t frames =
        seconds > 0.0f ? static_cast<std::size_t>(seconds * static_cast<float>(rate) + 0.5f) : 0u;

    PcmAudio result{1, rate, 16, std::vector<std::uint8_t>(frames * 2u)};
    constexpr float kTwoPi = 6.28318530717958647692f;
    for (std::size_t idx = 0u; idx < frames; ++idx) {
        const float sec = static_cast<float>(idx) / static_cast<float>(rate);
        const float val = std::clamp(std::sin(kTwoPi * freqHz * sec) * gain, -1.0f, 1.0f);
        detail::putLe16(&result.data[idx * 2u], static_cast<std::int16_t>(val * 32767.0f));
    }
    return result;
}

inline std::vector<std::int16_t> asInt16(const PcmAudio& a) {
    if (a.bitsPerSample == 16) {
        const std::size_t count = a.data.size() / 2u;
        std::vector<std::int16_t> samples(count);
        for (std::size_t idx = 0u; idx < count; ++idx) {
            samples[idx] = static_cast<std::int16_t>(detail::le16(&a.data[idx * 2u]));
        }
        return samples;
    }
    if (a.bitsPerSample == 8) {
        // 8-bit WAV PCM is unsigned centered at 128.
        std::vector<std::int16_t> samples(a.data.size());
        for (std::size_t idx = 0u; idx < a.data.size(); ++idx) {
            samples[idx] = static_cast<std::int16_t>((static_cast<int>(a.data[idx]) - 128) * 256);
        }
        return samples;
    }
    return {};
}

enum class AudioFormat { Unknown, Wav, Ogg, Mp3 };

inline AudioFormat detectFormat(const std::string& filename) {
    if (filename.size() < 4u) return AudioFormat::Unknown;
    std::string tail = filename.substr(filename.size() - 4u);
    for (char& ch : tail) {
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch + ('a' - 'A'));
    }
    if (tail == ".wav") return AudioFormat::Wav;
    if (tail == ".ogg") return AudioFormat::Ogg;
    if (tail == ".mp3") return AudioFormat::Mp3;
    return AudioFormat::Unknown;
}

} // namespace IKore::audio
