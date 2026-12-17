#pragma once

#include "core/sim/Fixed.h"

#include <cstdint>

namespace IKore::sim {

class StateHash {
public:
    void add(std::uint64_t word) {
        acc_ ^= word;
        acc_ *= kFnvPrime;
    }
    void addI64(std::int64_t v) { add(static_cast<std::uint64_t>(v)); }
    void addU32(std::uint32_t v) { add(static_cast<std::uint64_t>(v)); }
    // Zero-extend 32-bit signed integers so negative values match unsigned 32-bit bit patterns.
    void addI32(std::int32_t v) { add(static_cast<std::uint64_t>(static_cast<std::uint32_t>(v))); }
    void addFixed(Fixed v) { addI32(v.raw); }

    std::uint64_t digest() const { return acc_; }
    void reset() { acc_ = kFnvBasis; }

private:
    static constexpr std::uint64_t kFnvBasis = 14695981039346656037ULL;
    static constexpr std::uint64_t kFnvPrime = 1099511628211ULL;
    std::uint64_t acc_ = kFnvBasis;
};

} // namespace IKore::sim
