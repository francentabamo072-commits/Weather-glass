#pragma once

#include "JavaRandom.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace weather_glass::sim {

struct RainDetail {
    int width{};
    std::array<float, 6> sizeWeights{};
    int weightCount{};
    int maxSize{};
    int runSize{};
    int runStart{};
    int runMax{};
    int runStop{};
    float dropsPerSecond{};
    int maxDrops{};

    static RainDetail of(int pixels) noexcept;
    [[nodiscard]] float scale() const noexcept { return static_cast<float>(width) / 32.0f; }
};

enum class RainStyle : int { Drops = 0, Streaks = 1 };

struct RainSurfaceConfig {
    float intensity{1.0f};
    float amount{1.0f};
    RainStyle style{RainStyle::Drops};
    std::array<float, 4> sideShare{1.0f, 1.0f, 1.0f, 1.0f};
    std::array<float, 4> sideLean{};
    int usedSides{16}; // 8 = two panels, 16 = all four panels
};

class RainSurface {
public:
    static constexpr int PanelCount = 4;
    static constexpr int StripsPerPanel = 4;
    static constexpr int StripCount = 16;
    static constexpr float FixedStepSeconds = 0.05f;

    explicit RainSurface(int pixels = 16, bool flat = false);
    ~RainSurface();

    // Advances the persistent simulation by exactly one 20 Hz step.
    // Returns true when at least one film strip changed.
    bool tick(const RainSurfaceConfig& config);
    void evenOut() noexcept { evening_ = 100; }
    void clear() noexcept;

    [[nodiscard]] int width() const noexcept { return detail_.width; }
    [[nodiscard]] int stripHeight() const noexcept { return detail_.width * 4; }
    [[nodiscard]] bool dry() const noexcept { return empty_; }
    [[nodiscard]] std::size_t count() const noexcept;
    [[nodiscard]] std::size_t runningCount() const noexcept;
    [[nodiscard]] std::size_t count(int side) const noexcept;
    [[nodiscard]] bool changed(int strip) const noexcept;
    [[nodiscard]] const std::vector<std::uint8_t>& pixels(int strip) const noexcept;

private:
    struct Drop;
    struct Trickle;
    struct Panel;

    RainDetail detail_;
    bool flat_{};
    float slide_{1.0f};
    int style_{-1};
    bool empty_{true};
    int evening_{};
    std::array<std::vector<std::uint8_t>, StripCount> strips_;
    std::array<bool, StripCount> changed_{};
    std::array<std::unique_ptr<Panel>, PanelCount> panels_;

    friend struct Panel;
};

} // namespace weather_glass::sim
