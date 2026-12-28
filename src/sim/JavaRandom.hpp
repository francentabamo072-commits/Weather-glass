#pragma once
#include <cstdint>

namespace weather_glass::sim {

// java.util.Random-compatible 48-bit LCG. This preserves the original mod's
// seeded surface layouts and repeatable detail patterns.
class JavaRandom {
public:
    explicit JavaRandom(std::int64_t seed = 0) noexcept { setSeed(seed); }

    void setSeed(std::int64_t seed) noexcept {
        seed_ = (static_cast<std::uint64_t>(seed) ^ multiplier) & mask;
    }

    std::uint32_t next(unsigned bits) noexcept {
        seed_ = (seed_ * multiplier + addend) & mask;
        return static_cast<std::uint32_t>(seed_ >> (48U - bits));
    }

    float nextFloat() noexcept {
        return static_cast<float>(next(24)) / 16777216.0f;
    }

    bool nextBoolean() noexcept { return next(1) != 0; }

    std::int32_t nextInt(std::int32_t bound) noexcept {
        if (bound <= 0) return 0;
        const auto ubound = static_cast<std::uint32_t>(bound);
        if ((ubound & (ubound - 1U)) == 0U) {
            return static_cast<std::int32_t>((ubound * static_cast<std::uint64_t>(next(31))) >> 31U);
        }
        std::uint32_t bits = 0;
        std::uint32_t value = 0;
        do {
            bits = next(31);
            value = bits % ubound;
        } while (static_cast<std::int32_t>(bits - value + (ubound - 1U)) < 0);
        return static_cast<std::int32_t>(value);
    }

private:
    static constexpr std::uint64_t multiplier = 0x5DEECE66DULL;
    static constexpr std::uint64_t addend = 0xBULL;
    static constexpr std::uint64_t mask = (1ULL << 48U) - 1ULL;
    std::uint64_t seed_{};
};

} // namespace weather_glass::sim
