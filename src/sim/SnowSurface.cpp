#include "SnowSurface.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

namespace weather_glass::sim {
namespace {
struct FlakePixel { int dx; int dy; std::uint32_t rgb; int alpha; };
constexpr std::array<FlakePixel, 1> Single{{
    {0, 0, 0xFFFFFFU, 90}
}};
constexpr std::array<FlakePixel, 2> Pair{{
    {0, 0, 0xFFFFFFU, 90}, {1, 1, 15531003U, 75}
}};
constexpr std::array<FlakePixel, 5> Small{{
    {0, 0, 0xFFFFFFU, 95}, {-1, 0, 15531003U, 80}, {1, 0, 15531003U, 80},
    {0, -1, 15531003U, 80}, {0, 1, 15531003U, 80}
}};
constexpr std::array<FlakePixel, 13> Large{{
    {0, 0, 0xFFFFFFU, 95}, {-1, 0, 0xFFFFFFU, 85}, {1, 0, 0xFFFFFFU, 85},
    {0, -1, 0xFFFFFFU, 85}, {0, 1, 0xFFFFFFU, 85}, {-2, 0, 12375295U, 70},
    {2, 0, 12375295U, 70}, {0, -2, 12375295U, 70}, {0, 2, 12375295U, 70},
    {-1, -1, 12375295U, 60}, {1, -1, 12375295U, 60},
    {-1, 1, 12375295U, 60}, {1, 1, 12375295U, 60}
}};
}

struct SnowSurface::Strip {
    struct Flake {
        int x{};
        int y{};
        int kind{};
        int life{-1};
        int lifeTotal{};
    };

    JavaRandom random;
    std::vector<Flake> flakes;
    std::vector<float> alpha;
    std::vector<std::uint32_t> color;
    std::vector<std::uint8_t>& rgba;
    float carry{};
    bool renderedEmpty{};
    bool stripChanged{};
    bool fresh{true};
    const int width;
    const int height;
    const float scale;
    const std::array<float, 4>& weights;

    Strip(int index, int pixels, std::vector<std::uint8_t>& output,
          const std::array<float, 4>& shapeWeights)
        : random(23055LL + 104729LL * index + pixels),
          alpha(static_cast<std::size_t>(pixels * pixels * 4), 0.0f),
          color(static_cast<std::size_t>(pixels * pixels * 4), 0xFFFFFFU),
          rgba(output),
          width(pixels),
          height(pixels * 4),
          scale(static_cast<float>(pixels) / 32.0f),
          weights(shapeWeights) {
        flakes.reserve(static_cast<std::size_t>(140.0f * scale * scale * 3.0f + 16.0f));
    }

    void land() {
        const float r = random.nextFloat();
        int kind = 0;
        float sum = weights[0];
        while (kind < 3 && r >= sum) sum += weights[static_cast<std::size_t>(++kind)];
        Flake flake;
        flake.kind = kind;
        const int margin = kind >= 3 ? 3 : 2;
        flake.x = margin + random.nextInt(width - 2 * margin);
        flake.y = random.nextInt(height);
        flakes.push_back(flake);
    }

    bool tick(float snow, float amount) {
        stripChanged = false;
        bool dirty = fresh;
        const bool snowing = snow > 0.05f;
        if (snowing) {
            const float strength = std::min(snow, 1.4f);
            carry += 6.0f * scale * scale * amount * strength * 0.05f;
            const int cap = static_cast<int>(140.0f * scale * scale * amount * strength);
            while (carry >= 1.0f) {
                carry -= 1.0f;
                if (static_cast<int>(flakes.size()) >= cap) continue;
                land();
                dirty = true;
            }
        }
        for (std::size_t i = flakes.size(); i-- > 0;) {
            Flake& flake = flakes[i];
            dirty = dirty || (flake.life >= 0 && static_cast<float>(flake.life) < static_cast<float>(flake.lifeTotal) * 0.4f);
            if (snowing) {
                flake.life = -1;
            } else if (flake.life < 0) {
                flake.life = flake.lifeTotal = 20 * (20 + random.nextInt(41));
            } else if (--flake.life <= 0) {
                flakes.erase(flakes.begin() + static_cast<std::ptrdiff_t>(i));
                dirty = true;
                continue;
            }
            dirty = dirty || (flake.life >= 0 && static_cast<float>(flake.life) < static_cast<float>(flake.lifeTotal) * 0.4f);
        }
        if (flakes.empty()) {
            if (renderedEmpty) return false;
            renderedEmpty = true;
            dirty = true;
        } else {
            renderedEmpty = false;
        }
        if (!dirty) return false;
        fresh = false;
        render();
        stripChanged = true;
        return true;
    }

    void render() {
        std::fill(alpha.begin(), alpha.end(), 0.0f);
        for (const Flake& flake : flakes) {
            float fade = 1.0f;
            int kind = flake.kind;
            if (flake.life >= 0) {
                const float left = static_cast<float>(flake.life) / static_cast<float>(flake.lifeTotal);
                fade = std::min(1.0f, left / 0.4f);
                if (left < 0.25f) kind = std::min(kind, 1);
            }
            const auto plot = [&](const FlakePixel& cell) {
                const int x = flake.x + cell.dx;
                if (x < 0 || x >= width) return;
                const int y = (flake.y + cell.dy) % height;
                const std::size_t index = static_cast<std::size_t>(y * width + x);
                const float a = static_cast<float>(cell.alpha) / 100.0f * fade;
                if (a <= alpha[index]) return;
                alpha[index] = a;
                color[index] = cell.rgb;
            };
            if (kind == 0) for (const auto& cell : Single) plot(cell);
            else if (kind == 1) for (const auto& cell : Pair) plot(cell);
            else if (kind == 2) for (const auto& cell : Small) plot(cell);
            else for (const auto& cell : Large) plot(cell);
        }
        for (std::size_t i = 0; i < alpha.size(); ++i) {
            const float a = alpha[i];
            const std::uint32_t c = a > 0.0f ? color[i] : 0xFFFFFFU;
            const std::size_t o = i * 4U;
            rgba[o] = static_cast<std::uint8_t>((c >> 16U) & 255U);
            rgba[o + 1] = static_cast<std::uint8_t>((c >> 8U) & 255U);
            rgba[o + 2] = static_cast<std::uint8_t>(c & 255U);
            rgba[o + 3] = static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::lround(a * 255.0f)), 0, 255));
        }
    }

    void clear() {
        flakes.clear();
        fresh = true;
        std::fill(rgba.begin(), rgba.end(), 0);
        std::fill(alpha.begin(), alpha.end(), 0.0f);
        stripChanged = true;
        renderedEmpty = false;
    }
};

SnowSurface::~SnowSurface() = default;

SnowSurface::SnowSurface(int pixels)
    : width_(pixels >= 64 ? 64 : (pixels <= 16 ? 16 : 32)),
      height_(width_ * 4),
      scale_(static_cast<float>(width_) / 32.0f),
      shapeWeights_(width_ >= 64
          ? std::array<float, 4>{0.45f, 0.25f, 0.20f, 0.10f}
          : (width_ <= 16
              ? std::array<float, 4>{0.80f, 0.15f, 0.05f, 0.0f}
              : std::array<float, 4>{0.60f, 0.25f, 0.12f, 0.03f})) {
    for (int i = 0; i < StripCount; ++i) {
        auto& output = pixels_[static_cast<std::size_t>(i)];
        output.assign(static_cast<std::size_t>(width_ * height_ * 4), 0);
        strips_[static_cast<std::size_t>(i)] = std::make_unique<Strip>(i, width_, output, shapeWeights_);
    }
}

bool SnowSurface::tick(float snow, float amount) {
    changed_.fill(false);
    if (amount <= 0.0f) {
        if (empty_) return false;
        clear();
    }
    bool anyChanged = false;
    bool anyFlakes = false;
    for (int i = 0; i < StripCount; ++i) {
        Strip& strip = *strips_[static_cast<std::size_t>(i)];
        anyChanged = strip.tick(snow, amount) || anyChanged;
        anyFlakes = anyFlakes || !strip.flakes.empty();
        changed_[static_cast<std::size_t>(i)] = strip.stripChanged;
    }
    empty_ = !anyFlakes;
    return anyChanged;
}

void SnowSurface::clear() noexcept {
    for (int i = 0; i < StripCount; ++i) {
        strips_[static_cast<std::size_t>(i)]->clear();
        changed_[static_cast<std::size_t>(i)] = true;
    }
    empty_ = true;
}

std::size_t SnowSurface::count() const noexcept {
    std::size_t n = 0;
    for (const auto& strip : strips_) n += strip->flakes.size();
    return n;
}

bool SnowSurface::changed(int strip) const noexcept {
    return strip >= 0 && strip < StripCount && changed_[static_cast<std::size_t>(strip)];
}

const std::vector<std::uint8_t>& SnowSurface::pixels(int strip) const noexcept {
    static const std::vector<std::uint8_t> empty;
    return strip >= 0 && strip < StripCount ? pixels_[static_cast<std::size_t>(strip)] : empty;
}

} // namespace weather_glass::sim
