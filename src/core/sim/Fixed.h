#pragma once

#include <cstdint>
#include <limits>

namespace IKore::sim {

class Fixed {
public:
    static constexpr int kFracBits = 16; // Q16.16 signed fixed point
    static constexpr std::int32_t kOneRaw = 1 << kFracBits;

    std::int32_t raw = 0;

    constexpr Fixed() = default;

    static constexpr Fixed fromRaw(std::int32_t r) {
        Fixed out;
        out.raw = r;
        return out;
    }

    static constexpr Fixed zero() { return fromRaw(0); }
    static constexpr Fixed one() { return fromRaw(kOneRaw); }

    static constexpr Fixed fromInt(int n) {
        return fromRaw(clampI32(static_cast<std::int64_t>(n) * kOneRaw));
    }

    static constexpr Fixed fromFraction(int num, int den) {
        if (den == 0) return fromRaw(saturateSign(num));
        return fromRaw(clampI32((static_cast<std::int64_t>(num) * kOneRaw) / den));
    }

    static Fixed fromFloat(double d) {
        const double scaled = d * static_cast<double>(kOneRaw);
        if (scaled >= static_cast<double>(kMax)) return fromRaw(kMax);
        if (scaled <= static_cast<double>(kMin)) return fromRaw(kMin);
        return fromRaw(static_cast<std::int32_t>(scaled));
    }

    constexpr int toInt() const { return static_cast<int>(raw >> kFracBits); }
    constexpr double toDouble() const {
        return static_cast<double>(raw) / static_cast<double>(kOneRaw);
    }

    constexpr Fixed operator+(Fixed rhs) const {
        return fromRaw(clampI32(static_cast<std::int64_t>(raw) + rhs.raw));
    }
    constexpr Fixed operator-(Fixed rhs) const {
        return fromRaw(clampI32(static_cast<std::int64_t>(raw) - rhs.raw));
    }
    constexpr Fixed operator-() const {
        return fromRaw(clampI32(-static_cast<std::int64_t>(raw)));
    }
    constexpr Fixed operator*(Fixed rhs) const {
        return fromRaw(clampI32((static_cast<std::int64_t>(raw) * rhs.raw) >> kFracBits));
    }
    constexpr Fixed operator/(Fixed rhs) const {
        if (rhs.raw == 0) return fromRaw(saturateSign(raw));
        return fromRaw(clampI32((static_cast<std::int64_t>(raw) * kOneRaw) / rhs.raw));
    }

    constexpr Fixed& operator+=(Fixed rhs) { return *this = *this + rhs; }
    constexpr Fixed& operator-=(Fixed rhs) { return *this = *this - rhs; }
    constexpr Fixed& operator*=(Fixed rhs) { return *this = *this * rhs; }
    constexpr Fixed& operator/=(Fixed rhs) { return *this = *this / rhs; }

    constexpr bool operator==(Fixed rhs) const { return raw == rhs.raw; }
    constexpr bool operator!=(Fixed rhs) const { return raw != rhs.raw; }
    constexpr bool operator<(Fixed rhs) const { return raw < rhs.raw; }
    constexpr bool operator<=(Fixed rhs) const { return raw <= rhs.raw; }
    constexpr bool operator>(Fixed rhs) const { return raw > rhs.raw; }
    constexpr bool operator>=(Fixed rhs) const { return raw >= rhs.raw; }

    constexpr Fixed abs() const { return raw < 0 ? -(*this) : *this; }

    static constexpr std::uint64_t isqrt(std::uint64_t n) {
        std::uint64_t rem = n;
        std::uint64_t root = 0;
        std::uint64_t place = std::uint64_t{1} << 62;
        while (place > rem) place >>= 2;
        while (place != 0) {
            const std::uint64_t trial = root + place;
            root >>= 1;
            if (rem >= trial) {
                rem -= trial;
                root += place;
            }
            place >>= 2;
        }
        return root;
    }

    static constexpr Fixed sqrt(Fixed x) {
        if (x.raw <= 0) return zero();
        const auto root = isqrt(static_cast<std::uint64_t>(x.raw) << kFracBits);
        return fromRaw(clampI32(static_cast<std::int64_t>(root)));
    }

private:
    static constexpr std::int32_t kMin = std::numeric_limits<std::int32_t>::min();
    static constexpr std::int32_t kMax = std::numeric_limits<std::int32_t>::max();

    static constexpr std::int32_t saturateSign(std::int64_t v) noexcept {
        return v < 0 ? kMin : kMax;
    }

    static constexpr std::int32_t clampI32(std::int64_t v) noexcept {
        if (v > kMax) return kMax;
        if (v < kMin) return kMin;
        return static_cast<std::int32_t>(v);
    }
};

} // namespace IKore::sim
