#pragma once
#include <cstdint>
#include <vector>

namespace weather_glass::sim::patterns {

constexpr int FrostTop = 1;
constexpr int FrostBottom = 2;
constexpr int FrostLeft = 4;
constexpr int FrostRight = 8;

void drawFrost(std::vector<std::uint8_t>& rgba, int size, int edgeMask,
               float frost, float snow, int variant = 0, bool wavy = false);
void drawFog(std::vector<std::uint8_t>& rgba, int size, int edgeMask,
             float strength, int variant, int opacityPercent = 100,
             int whitenessPercent = 0);
void drawFrostRim(std::vector<std::uint8_t>& rgba, int size, int edgeMask,
                  float frost, int variant, float visibility, int style);
void drawDust(std::vector<std::uint8_t>& rgba, int size, int edgeMask,
              float dust, bool redSand);

} // namespace weather_glass::sim::patterns
