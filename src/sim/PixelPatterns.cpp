#include "PixelPatterns.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace weather_glass::sim::patterns {
namespace {
using RGB = std::array<int, 3>;
constexpr RGB Dense{236, 246, 255};
constexpr RGB Crystal{200, 220, 255};
constexpr RGB Ice{161, 195, 255};
constexpr RGB Sparkle{255, 255, 255};
constexpr RGB Snow{244, 252, 252};
constexpr RGB SnowShade{220, 236, 246};
constexpr RGB SnowTop{255, 255, 255};
constexpr RGB SnowBody{247, 254, 254};
constexpr RGB SnowLow{240, 253, 253};
constexpr RGB Fog{232, 240, 246};
constexpr std::array<RGB, 5> Sand{{
    {219, 207, 163}, {213, 196, 150}, {227, 218, 176}, {200, 181, 132}, {176, 154, 106}
}};
constexpr std::array<RGB, 5> RedSand{{
    {191, 103, 33}, {178, 96, 31}, {205, 113, 40}, {160, 84, 30}, {132, 70, 26}
}};

float hash(int x, int y, int salt) noexcept {
    std::uint32_t h = static_cast<std::uint32_t>(x) * 668265261U ^
                      static_cast<std::uint32_t>(y) * 374761393U ^
                      static_cast<std::uint32_t>(salt) * 0x9E3779B9U;
    h ^= h >> 15U;
    h *= 0x85EBCA6BU;
    h ^= h >> 13U;
    return static_cast<float>(h & 0xFFFFU) / 65535.0f;
}

float falloff(int distance, float reach) noexcept {
    return std::exp(-static_cast<float>(distance) / reach);
}

float wave(bool wavy, int variant, int edge, float t) noexcept {
    if (!wavy) return 1.0f;
    const float a = -0.35f + 0.9f * hash(variant, edge, 201);
    const float b = -0.3f + 0.6f * hash(variant, edge, 202);
    const float c = -0.2f + 0.4f * hash(variant, edge, 203);
    constexpr float pi = 3.14159265358979323846f;
    return std::max(0.3f, 1.0f + a * std::sin(pi * t) +
        b * std::sin(2.0f * pi * t) + c * std::sin(3.0f * pi * t));
}

float edgeDistance(int mask, int x, int y, int size) noexcept {
    float d = 2.0f * static_cast<float>(size);
    if (mask & FrostTop) d = std::min(d, static_cast<float>(y));
    if (mask & FrostBottom) d = std::min(d, static_cast<float>(size - 1 - y) * 0.5f);
    if (mask & FrostLeft) d = std::min(d, static_cast<float>(x));
    if (mask & FrostRight) d = std::min(d, static_cast<float>(size - 1 - x));
    return d;
}

float smooth(float fx, float fy, int cells, int salt) noexcept {
    const float gx = fx * static_cast<float>(cells);
    const float gy = fy * static_cast<float>(cells);
    const int x0 = static_cast<int>(std::floor(gx));
    const int y0 = static_cast<int>(std::floor(gy));
    float tx = gx - static_cast<float>(x0);
    float ty = gy - static_cast<float>(y0);
    tx = tx * tx * (3.0f - 2.0f * tx);
    ty = ty * ty * (3.0f - 2.0f * ty);
    const auto mod = [cells](int n) { const int r = n % cells; return r < 0 ? r + cells : r; };
    const float a = hash(mod(x0), mod(y0), salt);
    const float b = hash(mod(x0 + 1), mod(y0), salt);
    const float c = hash(mod(x0), mod(y0 + 1), salt);
    const float d = hash(mod(x0 + 1), mod(y0 + 1), salt);
    return a + (b - a) * tx + (c + (d - c) * tx - (a + (b - a) * tx)) * ty;
}

void put(std::vector<std::uint8_t>& out, int size, int x, int y,
         const RGB& color, float alpha) {
    if (x < 0 || y < 0 || x >= size || y >= size) return;
    const std::size_t o = (static_cast<std::size_t>(y) * static_cast<std::size_t>(size) +
                           static_cast<std::size_t>(x)) * 4U;
    const int a = static_cast<int>(std::lround(std::clamp(alpha, 0.0f, 1.0f) * 255.0f));
    if (a <= out[o + 3]) return;
    out[o] = static_cast<std::uint8_t>(color[0]);
    out[o + 1] = static_cast<std::uint8_t>(color[1]);
    out[o + 2] = static_cast<std::uint8_t>(color[2]);
    out[o + 3] = static_cast<std::uint8_t>(a);
}

float bandWave(int variant, int edge, float t) noexcept {
    return 1.0f + (wave(true, variant, edge, t) - 1.0f) * 0.35f;
}

void frosted(std::vector<std::uint8_t>& out, int size, int mask, float frost, int variant) {
    std::fill(out.begin(), out.end(), 0);
    const float k = static_cast<float>(size) / 32.0f;
    const float reach = std::max(1.5f, frost * 8.0f * k) * 1.35f;
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const float across = (static_cast<float>(x) + 0.5f) / static_cast<float>(size);
            const float down = (static_cast<float>(y) + 0.5f) / static_cast<float>(size);
            float d = 99.0f;
            if (mask & FrostTop) d = std::min(d, static_cast<float>(y) / bandWave(variant, FrostTop, across));
            if (mask & FrostBottom) d = std::min(d, static_cast<float>(size - 1 - y) / bandWave(variant, FrostBottom, across));
            if (mask & FrostLeft) d = std::min(d, static_cast<float>(x) / bandWave(variant, FrostLeft, down));
            if (mask & FrostRight) d = std::min(d, static_cast<float>(size - 1 - x) / bandWave(variant, FrostRight, down));
            const float t = d / reach;
            if (t >= 1.0f) continue;
            const int band = static_cast<int>(t * 7.0f);
            const float f = static_cast<float>(band) / 6.0f;
            const float alpha = 0.82f - static_cast<float>(band) * 0.115f;
            RGB c{};
            for (int channel = 0; channel < 3; ++channel) {
                c[static_cast<std::size_t>(channel)] = static_cast<int>(std::lround(
                    static_cast<float>(Dense[static_cast<std::size_t>(channel)]) +
                    static_cast<float>(Ice[static_cast<std::size_t>(channel)] - Dense[static_cast<std::size_t>(channel)]) * f));
            }
            put(out, size, x, y, c, alpha);
            if (hash(x, y, 77 + variant) > 0.985f) put(out, size, x, y, Sparkle, 0.95f);
        }
    }
}

float driftHeight(int mask, float x, float dust) noexcept {
    float corner = 0.0f;
    if (mask & FrostLeft) corner = std::max(corner, 1.0f - x / 10.0f);
    if (mask & FrostRight) corner = std::max(corner, 1.0f - (31.0f - x) / 10.0f);
    const float bump = 0.5f + 0.5f * std::sin(x * 0.55f + 1.3f);
    const float height = 1.5f + 2.5f * dust + 1.5f * bump +
        (2.0f + 5.0f * dust) * std::pow(corner, 1.5f) + hash(static_cast<int>(x), 0, 71);
    return height * std::min(1.0f, dust * 3.0f);
}

float blotch(float x, float y) noexcept {
    const int x0 = static_cast<int>(std::floor(x / 8.0f));
    const int y0 = static_cast<int>(std::floor(y / 8.0f));
    const float fx = x / 8.0f - static_cast<float>(x0);
    const float fy = y / 8.0f - static_cast<float>(y0);
    const float top = hash(x0, y0, 5) * (1.0f - fx) + hash(x0 + 1, y0, 5) * fx;
    const float bottom = hash(x0, y0 + 1, 5) * (1.0f - fx) + hash(x0 + 1, y0 + 1, 5) * fx;
    return top * (1.0f - fy) + bottom * fy;
}

} // namespace

void drawFrost(std::vector<std::uint8_t>& out, int size, int mask,
               float frost, float snow, int variant, bool wavy) {
    if (size <= 0) return;
    out.assign(static_cast<std::size_t>(size * size * 4), 0);
    const float k = static_cast<float>(size) / 32.0f;
    const float reach = std::max(0.5f, frost * 6.0f * k);
    const float snowHeight = snow * 3.0f * k;
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const std::size_t o = (static_cast<std::size_t>(y) * size + x) * 4U;
            const float across = (static_cast<float>(x) + 0.5f) / static_cast<float>(size);
            const float down = (static_cast<float>(y) + 0.5f) / static_cast<float>(size);
            float field = 0.0f;
            if (mask & FrostTop) field += falloff(y, reach * wave(wavy, variant, FrostTop, across));
            if (mask & FrostBottom) field += falloff(size - 1 - y, reach * wave(wavy, variant, FrostBottom, across));
            if (mask & FrostLeft) field += falloff(x, reach * wave(wavy, variant, FrostLeft, down));
            if (mask & FrostRight) field += falloff(size - 1 - x, reach * wave(wavy, variant, FrostRight, down));

            RGB c{};
            bool hasColor = false;
            float alpha = 0.0f;
            const int clump = size <= 16 ? 1 : 2;
            const float n = 0.6f * hash(x / clump, y / clump, 17 + 131 * variant) +
                            0.4f * hash(x, y, 91 + 57 * variant);
            const float v = field * (0.55f + 0.9f * n);
            if (frost > 0.02f && field > 0.0f && v > 0.6f) {
                if (v > 1.25f) { c = Dense; alpha = 0.85f; }
                else if (v > 0.85f) { c = Crystal; alpha = 0.65f; }
                else { c = Ice; alpha = 0.45f; }
                if (hash(x, y, 7 + 13 * variant) > 0.96f) { c = Sparkle; alpha = 0.95f; }
                hasColor = true;
            }

            if ((mask & FrostBottom) && size <= 16) {
                int full = 2 + (hash(x / 3, 0, 33) > 0.6f ? 1 : 0);
                if (mask & FrostLeft) full = std::max(full, 5 - x / 2);
                if (mask & FrostRight) full = std::max(full, 5 - (size - 1 - x) / 2);
                const int fromBottom = size - 1 - y;
                const int height = static_cast<int>(std::lround(static_cast<float>(full) * snow));
                if (fromBottom < height) {
                    c = fromBottom == height - 1 ? SnowTop : (fromBottom == 0 && height > 2 ? SnowLow : SnowBody);
                    alpha = 0.96f;
                    hasColor = true;
                }
            } else if ((mask & FrostBottom) && snowHeight > 0.3f) {
                const float fromBottom = static_cast<float>(size - 1 - y);
                const float bump = (hash(x / 2, 0, 33) - 0.5f) * 1.6f * k;
                const float top = snowHeight + bump;
                if (fromBottom < top) {
                    c = fromBottom > top - 1.0f ? SnowShade : Snow;
                    alpha = 0.95f;
                    hasColor = true;
                }
            }

            if (hasColor) {
                out[o] = static_cast<std::uint8_t>(c[0]);
                out[o + 1] = static_cast<std::uint8_t>(c[1]);
                out[o + 2] = static_cast<std::uint8_t>(c[2]);
                out[o + 3] = static_cast<std::uint8_t>(std::lround(alpha * 255.0f));
            } else {
                out[o] = static_cast<std::uint8_t>(-20);
                out[o + 1] = static_cast<std::uint8_t>(-10);
                out[o + 2] = static_cast<std::uint8_t>(-1);
                out[o + 3] = 0;
            }
        }
    }
}

void drawFog(std::vector<std::uint8_t>& out, int size, int mask,
             float strength, int variant, int opacityPercent, int whitenessPercent) {
    (void)mask;
    if (size <= 0) return;
    out.resize(static_cast<std::size_t>(size * size * 4));
    const float w = std::clamp(static_cast<float>(whitenessPercent) / 100.0f, 0.0f, 1.0f);
    const RGB color{
        static_cast<int>(std::lround(Fog[0] + (255 - Fog[0]) * w)),
        static_cast<int>(std::lround(Fog[1] + (255 - Fog[1]) * w)),
        static_cast<int>(std::lround(Fog[2] + (255 - Fog[2]) * w))
    };
    const float thickness = static_cast<float>(opacityPercent) / 100.0f;
    const float amount = std::min(1.0f, strength * 1.25f) * thickness;
    const int clump = size <= 16 ? 1 : size / 16;
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const std::size_t o = (static_cast<std::size_t>(y) * size + x) * 4U;
            const float fx = (static_cast<float>(x) + 0.5f) / static_cast<float>(size);
            const float fy = (static_cast<float>(y) + 0.5f) / static_cast<float>(size);
            const float a = (0.22f + 0.05f * (smooth(fx, fy, 3, 11) - 0.5f) +
                0.03f * (hash(x / clump, y / clump, 5 + variant * 0) - 0.5f)) * amount;
            out[o] = static_cast<std::uint8_t>(color[0]);
            out[o + 1] = static_cast<std::uint8_t>(color[1]);
            out[o + 2] = static_cast<std::uint8_t>(color[2]);
            out[o + 3] = static_cast<std::uint8_t>(std::lround(std::clamp(a, 0.0f, 1.0f) * 255.0f));
        }
    }
}

void drawFrostRim(std::vector<std::uint8_t>& out, int size, int mask,
                  float frost, int variant, float visibility, int style) {
    out.assign(static_cast<std::size_t>(std::max(0, size * size * 4)), 0);
    if (mask == 0 || visibility <= 0.0f || style == 2 || size <= 0) return;
    if (style == 1) frosted(out, size, mask, frost * 0.9f, variant);
    else drawFrost(out, size, mask, frost * 0.9f, 0.0f, variant, true);
    const float alpha = std::min(1.0f, visibility);
    for (std::size_t i = 3; i < out.size(); i += 4) {
        out[i] = static_cast<std::uint8_t>(std::lround(static_cast<float>(out[i]) * alpha));
    }
}

void drawDust(std::vector<std::uint8_t>& out, int size, int mask, float dust, bool redSand) {
    if (size <= 0) return;
    const auto& palette = redSand ? RedSand : Sand;
    out.assign(static_cast<std::size_t>(size * size * 4), 0);
    if (size <= 16) {
        for (int y = 0; y < 16; ++y) {
            for (int x = 0; x < 16; ++x) {
                const std::size_t o = (static_cast<std::size_t>(y) * 16U + static_cast<std::size_t>(x)) * 4U;
                int pi = 0;
                float a = 0.0f;
                if (dust > 0.02f) {
                    const float edge = edgeDistance(mask, x, y, 16);
                    a = 0.16f * dust + 0.45f * dust * std::exp(-edge / 2.0f);
                    const float depth = 1.0f + 2.5f * dust + (hash(x / 2, y / 2, 13) - 0.5f) * 2.0f;
                    if (edge < depth) {
                        pi = static_cast<int>(hash(x, y, 29) * 4.0f) & 3;
                        a = 0.75f;
                    } else if (hash(x, y, 41) < 0.05f * dust) {
                        pi = static_cast<int>(hash(x, y, 53) * 4.0f) & 3;
                        a = 0.9f;
                    }
                    if (mask & FrostBottom) {
                        int full = 2 + (hash(x / 3, 0, 71) > 0.6f ? 1 : 0);
                        if (mask & FrostLeft) full = std::max(full, 5 - x / 2);
                        if (mask & FrostRight) full = std::max(full, 5 - (15 - x) / 2);
                        const int fromBottom = 15 - y;
                        const int height = static_cast<int>(std::lround(static_cast<float>(full) * std::min(1.0f, dust * 1.4f)));
                        if (fromBottom < height) {
                            pi = fromBottom == height - 1 ? 2 : (fromBottom == 0 && height > 2 ? 3 :
                                static_cast<int>(hash(x, fromBottom, 67) * 2.0f));
                            a = 0.97f;
                        }
                    }
                }
                const RGB& c = palette[static_cast<std::size_t>(pi)];
                out[o] = static_cast<std::uint8_t>(c[0]);
                out[o + 1] = static_cast<std::uint8_t>(c[1]);
                out[o + 2] = static_cast<std::uint8_t>(c[2]);
                out[o + 3] = static_cast<std::uint8_t>(std::lround(std::min(1.0f, a) * 255.0f));
            }
        }
        return;
    }

    const float k = static_cast<float>(size) / 32.0f;
    const float reach = 0.1f + 0.9f * dust;
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const std::size_t o = (static_cast<std::size_t>(y) * size + x) * 4U;
            int pi = 0;
            float a = 0.0f;
            const float fy = static_cast<float>(y) / static_cast<float>(size - 1);
            if (dust > 0.02f) {
                const float edge = edgeDistance(mask, x, y, size) / k / 32.0f;
                const float cover = reach - edge * 2.4f + 0.15f * dust * fy * fy +
                    0.55f * (blotch(static_cast<float>(x) / k, static_cast<float>(y) / k) - 0.5f);
                const float n = 0.6f * hash(static_cast<int>(static_cast<float>(x) / (2.0f * k)),
                                             static_cast<int>(static_cast<float>(y) / (2.0f * k)), 13) +
                                0.4f * hash(x, y, 17);
                if (n < cover) {
                    pi = static_cast<int>(hash(x, y, 29) * 4.0f) & 3;
                    a = 0.55f + 0.3f * std::clamp(cover, 0.0f, 1.0f);
                }
                if (hash(x, y, 41) < 0.042f * dust || hash(x - 1, y, 41) < 0.042f * dust * 0.25f) {
                    pi = static_cast<int>(hash(x, y, 53) * 4.0f) & 3;
                    a = 0.9f;
                }
                if ((mask & FrostBottom) != 0) {
                    const float fromBottom = static_cast<float>(size - 1 - y);
                    const float drift = driftHeight(mask, static_cast<float>(x) / k, dust) * k;
                    if (fromBottom < drift) {
                        pi = fromBottom < k ? 4 : (fromBottom > drift - k ? 2 :
                            static_cast<int>(hash(x, y, 67) * 3.0f));
                        a = 0.97f;
                    }
                }
            }
            const RGB& c = palette[static_cast<std::size_t>(pi)];
            out[o] = static_cast<std::uint8_t>(c[0]);
            out[o + 1] = static_cast<std::uint8_t>(c[1]);
            out[o + 2] = static_cast<std::uint8_t>(c[2]);
            out[o + 3] = static_cast<std::uint8_t>(std::lround(a * 255.0f));
        }
    }
}

} // namespace weather_glass::sim::patterns
