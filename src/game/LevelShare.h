#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>

namespace IKore::game {

namespace detail {

inline std::uint64_t shareHash64(const std::string& payload) noexcept {
    // Wire-format FNV-1a seed preserved for content-addressed DD- code parity.
    std::uint64_t acc = 1469598103934665603ULL;
    for (unsigned char byte : payload) {
        acc ^= byte;
        acc *= 1099511628211ULL;
    }
    return acc;
}

inline std::string encodeCrockford32(std::uint64_t val, int width) {
    static constexpr char kCrockford[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
    std::string out(static_cast<std::size_t>(width), '0');
    for (int i = width - 1; i >= 0; --i) {
        out[static_cast<std::size_t>(i)] = kCrockford[val & 31u];
        val >>= 5;
    }
    return out;
}

inline constexpr char kUrlBase64[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

inline std::string toBase64Url(const std::string& bytes) {
    std::string out;
    out.reserve(((bytes.size() + 2) / 3) * 4);
    std::uint32_t acc = 0;
    int bits = 0;
    for (unsigned char ch : bytes) {
        acc = (acc << 8) | ch;
        bits += 8;
        while (bits >= 6) {
            bits -= 6;
            out.push_back(kUrlBase64[(acc >> bits) & 63u]);
        }
    }
    if (bits > 0) out.push_back(kUrlBase64[(acc << (6 - bits)) & 63u]);
    return out;
}

inline bool fromBase64Url(const std::string& text, std::string& bytes) {
    bytes.clear();
    if (text.size() % 4 == 1) return false;

    static const std::array<int, 256> kDecode = []() {
        std::array<int, 256> lut;
        lut.fill(-1);
        for (int i = 0; i < 64; ++i) lut[static_cast<unsigned char>(kUrlBase64[i])] = i;
        return lut;
    }();

    std::uint32_t acc = 0;
    int bits = 0;
    bytes.reserve((text.size() * 3) / 4);
    for (unsigned char ch : text) {
        const int val = kDecode[ch];
        if (val < 0) return false;
        acc = (acc << 6) | static_cast<std::uint32_t>(val);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            bytes.push_back(static_cast<char>((acc >> bits) & 0xFFu));
        }
    }
    return true;
}

inline std::string base64Encode(const std::string& bytes) { return toBase64Url(bytes); }

inline bool base64Decode(const std::string& text, std::string& bytes) {
    return fromBase64Url(text, bytes);
}

inline std::uint64_t fnv1a64(const std::string& payload) noexcept { return shareHash64(payload); }

inline std::string base32Crockford(std::uint64_t val, int width) {
    return encodeCrockford32(val, width);
}

} // namespace detail

inline std::string base64UrlEncode(const std::string& bytes) { return detail::toBase64Url(bytes); }

inline bool base64UrlDecode(const std::string& text, std::string& bytes) {
    return detail::fromBase64Url(text, bytes);
}

inline std::string shareCodeFor(const std::string& levelJson) {
    return "DD-" + detail::encodeCrockford32(detail::shareHash64(levelJson), 13);
}

inline std::string encodeShare(const std::string& levelJson) {
    return "DDL1:" + shareCodeFor(levelJson) + ":" + detail::toBase64Url(levelJson);
}

struct ShareImport {
    bool ok = false;
    std::string code;
    std::string levelJson;
};

inline ShareImport decodeShare(const std::string& share) {
    static constexpr const char* kTag = "DDL1:";
    static constexpr std::size_t kTagLen = 5;
    if (share.size() <= kTagLen || share.compare(0, kTagLen, kTag) != 0) return {};

    const std::size_t split = share.find(':', kTagLen);
    if (split == std::string::npos) return {};
    const std::string code = share.substr(kTagLen, split - kTagLen);
    const std::string encoded = share.substr(split + 1);

    std::string decoded;
    if (!detail::fromBase64Url(encoded, decoded)) return {};
    if (shareCodeFor(decoded) != code) return {};
    return {true, code, std::move(decoded)};
}

} // namespace IKore::game
