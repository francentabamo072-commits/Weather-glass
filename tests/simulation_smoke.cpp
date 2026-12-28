#include "sim/JavaRandom.hpp"
#include "sim/PixelPatterns.hpp"
#include "sim/RainSurface.hpp"
#include "sim/SnowSurface.hpp"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <numeric>
#include <vector>

using namespace weather_glass::sim;

static void testJavaRandom() {
    JavaRandom random(0);
    assert(static_cast<std::int32_t>(random.next(32)) == -1155484576);
    assert(static_cast<std::int32_t>(random.next(32)) == -723955400);
    JavaRandom floatRandom(0);
    const float firstFloat = floatRandom.nextFloat();
    assert(firstFloat > 0.7309f && firstFloat < 0.7311f);
}

static void testRainDrops() {
    RainSurface a(16);
    RainSurface b(16);
    RainSurfaceConfig cfg;
    cfg.intensity = 1.0f;
    cfg.amount = 1.0f;
    cfg.style = RainStyle::Drops;
    cfg.usedSides = 16;
    for (int i = 0; i < 600; ++i) {
        (void)a.tick(cfg);
        (void)b.tick(cfg);
    }
    assert(a.count() > 0);
    assert(a.runningCount() > 0);
    assert(a.count() == b.count());
    for (int strip = 0; strip < RainSurface::StripCount; ++strip) {
        assert(a.pixels(strip).size() == static_cast<std::size_t>(16 * 64 * 4));
        assert(a.pixels(strip) == b.pixels(strip));
    }

    cfg.intensity = 0.0f;
    for (int i = 0; i < 20; ++i) (void)a.tick(cfg);
    // Beads and trails dry out rather than vanishing immediately.
    assert(a.count() > 0);
}

static void testRainStreaks() {
    RainSurface rain(32);
    RainSurfaceConfig cfg;
    cfg.intensity = 1.0f;
    cfg.amount = 1.0f;
    cfg.style = RainStyle::Streaks;
    cfg.usedSides = 16;
    for (int i = 0; i < 240; ++i) (void)rain.tick(cfg);
    assert(rain.count() > 0);
    std::size_t alphaPixels = 0;
    for (int strip = 0; strip < RainSurface::StripCount; ++strip) {
        const auto& rgba = rain.pixels(strip);
        assert(rgba.size() == static_cast<std::size_t>(32 * 128 * 4));
        for (std::size_t i = 3; i < rgba.size(); i += 4) if (rgba[i] != 0) ++alphaPixels;
    }
    assert(alphaPixels > 0);
}

static void testSnowIsStationaryAndFades() {
    SnowSurface snow(32);
    for (int i = 0; i < 240; ++i) (void)snow.tick(1.0f, 1.0f);
    assert(snow.count() > 0);
    std::vector<std::vector<std::uint8_t>> saved;
    for (int strip = 0; strip < SnowSurface::StripCount; ++strip) saved.push_back(snow.pixels(strip));
    // With no fresh snowfall and no life expiration yet, flakes remain at their
    // original positions. The render may remain cached without a dirty update.
    (void)snow.tick(0.0f, 1.0f);
    assert(snow.count() > 0);
    for (int strip = 0; strip < SnowSurface::StripCount; ++strip) {
        assert(snow.pixels(strip).size() == static_cast<std::size_t>(32 * 128 * 4));
        assert(snow.pixels(strip) == saved[static_cast<std::size_t>(strip)]);
    }
}

static void testPatterns() {
    std::vector<std::uint8_t> frost;
    patterns::drawFrost(frost, 32, 15, 1.0f, 0.7f);
    assert(frost.size() == 32U * 32U * 4U);
    std::size_t frostAlpha = 0;
    for (std::size_t i = 3; i < frost.size(); i += 4) if (frost[i] != 0) ++frostAlpha;
    assert(frostAlpha > 0);

    std::vector<std::uint8_t> dust;
    patterns::drawDust(dust, 64, 15, 1.0f, false);
    assert(dust.size() == 64U * 64U * 4U);

    std::vector<std::uint8_t> redDust;
    patterns::drawDust(redDust, 64, 15, 1.0f, true);
    assert(redDust.size() == dust.size());
    assert(dust != redDust);

    std::vector<std::uint8_t> fog;
    patterns::drawFog(fog, 32, 15, 1.0f, 0);
    assert(fog.size() == 32U * 32U * 4U);

    std::vector<std::uint8_t> rim;
    patterns::drawFrostRim(rim, 32, 15, 1.0f, 2, 1.0f, 0);
    assert(rim.size() == 32U * 32U * 4U);
}

int main() {
    testJavaRandom();
    testRainDrops();
    testRainStreaks();
    testSnowIsStationaryAndFades();
    testPatterns();
    std::cout << "Weather Glass simulation smoke tests passed\n";
    return 0;
}
