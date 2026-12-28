#pragma once

#include "JavaRandom.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace weather_glass::sim {

class SnowSurface {
public:
    static constexpr int StripCount = 8;
    static constexpr float FixedStepSeconds = 0.05f;

    explicit SnowSurface(int pixels = 16);
    ~SnowSurface();

    // Snow flakes only land while snow > 0.05. Existing flakes remain fixed
    // and receive their original staggered fade/removal lifecycle.
    bool tick(float snow, float amount);
    void clear() noexcept;

    [[nodiscard]] int width() const noexcept { return width_; }
    [[nodiscard]] int stripHeight() const noexcept { return height_; }
    [[nodiscard]] std::size_t count() const noexcept;
    [[nodiscard]] bool changed(int strip) const noexcept;
    [[nodiscard]] const std::vector<std::uint8_t>& pixels(int strip) const noexcept;

private:
    struct Strip;
    int width_{};
    int height_{};
    float scale_{};
    std::array<float, 4> shapeWeights_{};
    std::array<std::unique_ptr<Strip>, StripCount> strips_;
    std::array<std::vector<std::uint8_t>, StripCount> pixels_;
    std::array<bool, StripCount> changed_{};
    bool empty_{true};
};

} // namespace weather_glass::sim
