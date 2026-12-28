#include "mod/MyMod.h"
#include "sim/PixelPatterns.hpp"
#include "sim/RainSurface.hpp"
#include "sim/SnowSurface.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include <unordered_set>
#include <unordered_map>
#include <pl/ModMenu.hpp>
#include <pl/memory/Hook.hpp>
#include <pl/memory/Signature.hpp>

namespace weather_glass {
namespace {
constexpr std::string_view kModuleId = "weather_glass.weather_hud";
constexpr std::string_view kMinecraftLibrary = "libminecraftpe.so";

constexpr std::string_view kWeatherTickSignature =
    "? ? ? A9 ? ? ? A9 FD 03 00 91 F3 03 00 AA ? ? ? F9 ? ? ? 39 ? ? ? 34 ? ? ? B9";
constexpr std::string_view kWeatherGetRainLevelSignature =
    "? ? ? F9 ? ? ? 39 ? ? ? 34 ? ? ? 2D 42 38 21 1E 40 08 20 1E 20 28 20 1E C0 03 5F D6 00 E4 00 2F C0 03 5F D6 ? ? ? BD C0 03 5F D6";
constexpr std::string_view kWeatherGetLightningLevelSignature =
    "? ? ? F9 ? ? ? 39 ? ? ? 34 ? ? ? 2D 42 38 21 1E 40 08 20 1E 20 28 20 1E C0 03 5F D6 00 E4 00 2F C0 03 5F D6 ? ? ? F9 ? ? ? 39";
constexpr std::string_view kNormalTickSignature =
    "? ? ? FC ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 ? ? ? D1 54 D0 3B D5 F3 03 00 AA ? ? ? F9 ? ? ? F8 ? ? ? 39";
constexpr std::string_view kRenderLevelSignature =
    "? ? ? D1 ? ? ? FD ? ? ? 6D ? ? ? 6D ? ? ? 6D ? ? ? A9 ? ? ? F9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 57 D0 3B D5 F3 03 00 AA";
constexpr std::string_view kTessBeginSignature =
    "? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 FD 03 00 91 ? ? ? 39 ? ? ? 39 08 01 09 2A";
constexpr std::string_view kTessColorSignature =
    "? ? ? 52 ? ? ? 39 04 01 27 1E 00 08 24 1E 21 08 24 1E 42 08 24 1E 63 08 24 1E 08 00 38 1E";
constexpr std::string_view kTessVertexSignature =
    "? ? ? A9 FD 43 01 91 5B D0 3B D5 68 17 40 F9 E8 17 00 F9 08 90 42 B9 09 94 42 B9 1F 01 09 6B";
constexpr std::string_view kRenderMeshSignature =
    "? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? A9 FD 03 00 91 ? ? ? D1 57 D0 3B D5 F6 03 00 AA E0 03 01 AA ? ? ? F9 F4 03 03 AA F5 03 02 AA";
constexpr std::string_view kGetBlockSignature =
    "? ? ? 71 ? ? ? 54 ? ? ? 35 ? ? ? F9 ? ? ? F9 40 00 1F D6 ? ? ? F9 ? ? ? F9";
constexpr std::string_view kIsSolidSignature =
    "? ? ? F9 ? ? ? B9 ? ? ? 29 ? ? ? F9 E1 03 08 2A 80 00 1F D6 ? ? ? D1";
constexpr std::string_view kGetBiomeSignature =
    "? ? ? D1 ? ? ? A9 ? ? ? F9 ? ? ? A9 ? ? ? 91 55 D0 3B D5 F3 03 00 AA F4 03 01 AA ? ? ? F9 ? ? ? F9 ? ? ? F9 ? ? ? F9 00 01 3F D6 ? ? ? B4";
constexpr std::string_view kBiomeTemperatureSignature =
    "? ? ? D1 ? ? ? 6D ? ? ? A9 ? ? ? F9 ? ? ? A9 ? ? ? A9 ? ? ? A9 ? ? ? 91 57 D0 3B D5 F6 03 00 AA";
constexpr std::string_view kGetTimeSignature =
    "? ? ? F9 08 51 46 F9 00 01 3F D6 08 00 40 F9 09 0D 40 F9 E8 03 00 91 20 01 3F D6 E8 03 40 F9";

using WeatherTickFn = void (*)(void *);
using WeatherLevelFn = float (*)(void *, float);
using TickFn = void (*)(void *);
using RenderFn = void (*)(void *, void *, void *);
using TessBeginFn = void (*)(void *, void *, int, int, int);
using TessColorFn = void (*)(void *, float, float, float, float);
using TessVertexFn = void (*)(void *, float, float, float);
using RenderMeshFn = void (*)(void *, void *, void *, char *);
using GetBlockFn = const void *(*)(void *, const void *, int32_t);
using IsSolidFn = bool (*)(void *, const void *);
using GetBiomeFn = void *(*)(void *, const void *);
using BiomeTemperatureFn = float (*)(void *, void *, void *);
using GetTimeFn = int (*)(void *);

struct Vec3 { float x, y, z; };
struct BlockPos { int32_t x, y, z; };
struct GlassBlock {
    int x, y, z;
    bool pane;
    bool paneAlongX;
    bool paneAlongZ;
    std::array<bool,4> exterior{};
    std::array<bool,4> weatherExposed{};
    bool topRainExposed{};
    bool precipitationAllowed{};
    bool cold{};
    bool dry{};
    bool redSand{};
};
struct PixelQuad { Vec3 a, b, c, d; uint32_t color; };

struct LaneCacheKey {
    int x;
    int y;
    int z;
    bool glassBlocks;
    bool operator==(const LaneCacheKey&) const = default;
};
struct LaneCacheHash {
    std::size_t operator()(const LaneCacheKey& key) const noexcept {
        std::size_t h = std::hash<int>{}(key.x);
        h ^= std::hash<int>{}(key.y) + 0x9e3779b9U + (h << 6U) + (h >> 2U);
        h ^= std::hash<int>{}(key.z) + 0x9e3779b9U + (h << 6U) + (h >> 2U);
        h ^= std::hash<bool>{}(key.glassBlocks) + 0x9e3779b9U + (h << 6U) + (h >> 2U);
        return h;
    }
};
std::unordered_map<LaneCacheKey, int, LaneCacheHash> gLaneStateCache;

std::vector<GlassBlock> gGlassCache;
std::chrono::steady_clock::time_point gLastGlassScan{};
int gLastGlassX = std::numeric_limits<int>::min();
int gLastGlassY = std::numeric_limits<int>::min();
int gLastGlassZ = std::numeric_limits<int>::min();
void* gLastGlassRegion = nullptr;

std::atomic<WeatherGlassMod *> gMod{nullptr};
std::atomic<void *> gLocalPlayer{nullptr};
std::atomic<float> gRainLevel{0.0f};
std::atomic<float> gSnowLevel{0.0f};
std::atomic<float> gLightningLevel{0.0f};
std::atomic<float> gDustLevel{0.0f};
std::atomic<bool> gColdBiomeHint{false};
std::atomic<bool> gDryBiomeHint{false};
std::atomic<bool> gRedSandHint{false};
std::atomic<bool> gHighAltitudeHint{false};
std::atomic<bool> gFrostInside{true};
std::atomic<bool> gBreathEnabled{true};
std::atomic<int> gFogOpacity{100};
std::atomic<int> gFogWhiteness{0};
std::atomic<int> gDropAmount{2};
std::atomic<int> gSnowAmount{2};
std::atomic<int> gDustAmount{2};
std::atomic<int> gRainDetail{0};
std::atomic<int> gSnowDetail{0};
std::atomic<int> gDustDetail{0};
std::atomic<int> gWeatherMode{0};
std::atomic<int> gDropStyle{0};
std::atomic<int64_t> gLastWetMs{0};
std::atomic<int64_t> gLastSnowMs{0};
std::atomic<int64_t> gLastDustMs{0};

std::unique_ptr<sim::RainSurface> gRainSurface;
std::unique_ptr<sim::RainSurface> gTopRainSurface;
std::unique_ptr<sim::SnowSurface> gSnowSurface;
int gRainSurfacePixels = 0;
int gTopRainSurfacePixels = 0;
int gSnowSurfacePixels = 0;
int64_t gSurfaceLastUpdateMs = 0;
int64_t gSurfaceAccumulatorMs = 0;
std::atomic<float> gFrostColdValue{0.7f};
std::atomic<float> gFrostWarmValue{0.45f};
std::atomic<float> gSnowLedgeValue{0.0f};
std::atomic<float> gDustFilmValue{0.0f};
bool gFilmDynamicsInitialized = false;

WeatherTickFn gOriginalWeatherTick = nullptr;
WeatherLevelFn gGetRainLevel = nullptr;
WeatherLevelFn gGetLightningLevel = nullptr;
uintptr_t gWeatherTickAddress = 0;
TickFn gOriginalTick = nullptr;
RenderFn gOriginalRender = nullptr;
uintptr_t gTickAddress = 0;
uintptr_t gRenderAddress = 0;
TessBeginFn gTessBegin = nullptr;
TessColorFn gTessColor = nullptr;
TessVertexFn gTessVertex = nullptr;
RenderMeshFn gRenderMesh = nullptr;
GetBlockFn gGetBlock = nullptr;
IsSolidFn gIsSolid = nullptr;
GetBiomeFn gGetBiome = nullptr;
BiomeTemperatureFn gBiomeTemperature = nullptr;
GetTimeFn gGetTime = nullptr;

bool valid(const void *p) { return reinterpret_cast<uintptr_t>(p) > 0x10000; }
int64_t clockMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}
template<class T> T &field(void *p, size_t o) {
    return *reinterpret_cast<T *>(reinterpret_cast<uintptr_t>(p) + o);
}
template<class T> const T &field(const void *p, size_t o) {
    return *reinterpret_cast<const T *>(reinterpret_cast<uintptr_t>(p) + o);
}

void weatherTick(void *weather) {
    if (gOriginalWeatherTick) gOriginalWeatherTick(weather);
    auto *mod = gMod.load(std::memory_order_acquire);
    if (!mod || !mod->isEnabled() || !valid(weather) || !gGetRainLevel || !gGetLightningLevel) return;
    const float rain = gGetRainLevel(weather, 1.0f);
    const float lightning = gGetLightningLevel(weather, 1.0f);
    if (!std::isfinite(rain) || !std::isfinite(lightning)) return;
    const float precipitation = std::clamp(rain, 0.0f, 1.4f);
    const float storm = std::clamp(lightning, 0.0f, 1.0f);
    const int mode = std::clamp(gWeatherMode.load(std::memory_order_acquire),0,3);
    // Keep the weather sample independent of the player's current biome.
    // Each glass block applies its own climate classification at render time.
    const float rainOut=mode==1?1.0f:(mode==0?precipitation:0.0f);
    const float snowOut=mode==2?1.0f:(mode==0?precipitation:0.0f);
    const float dustOut=mode==3?1.0f:(mode==0&&storm>0.15f?std::max(storm,precipitation*0.35f):0.0f);
    gRainLevel.store(rainOut,std::memory_order_release);
    gSnowLevel.store(snowOut,std::memory_order_release);
    gDustLevel.store(dustOut,std::memory_order_release);
    gLightningLevel.store(storm,std::memory_order_release);
    if(rainOut>0.2f) gLastWetMs.store(clockMs(),std::memory_order_release);
    if(snowOut>0.2f) gLastSnowMs.store(clockMs(),std::memory_order_release);
    if(dustOut>0.15f) gLastDustMs.store(clockMs(),std::memory_order_release);
}
void normalTick(void *actor) {
    if (gOriginalTick) gOriginalTick(actor);
    if (valid(actor)) gLocalPlayer.store(actor, std::memory_order_release);
}

std::string_view nameOf(const void *block) {
    if (!valid(block)) return {};
    const auto *type = field<const std::byte *>(block, 0x68);
    if (!valid(type)) return {};
    const auto *hash = type + 0x88 + 0x48;
    const auto kind = field<uint32_t>(hash, 0x20);
    if (kind == 0) {
        const auto &s = field<std::string>(hash, 0x8);
        return (!s.empty() && s.size() <= 256) ? std::string_view(s) : std::string_view{};
    }
    if (kind == 1) {
        const auto s = field<std::string_view>(hash, 0x8);
        return s.size() <= 256 ? s : std::string_view{};
    }
    return {};
}
bool isGlass(const void *block) {
    const auto n = nameOf(block);
    if (n.empty()) return false;
    return n.ends_with("glass") || n.ends_with("glass_pane");
}
bool isPane(const void *block) {
    const auto n = nameOf(block);
    return !n.empty() && n.ends_with("glass_pane");
}
bool isSandBlock(const void *block) {
    const auto n = nameOf(block);
    return n == "minecraft:sand" || n == "minecraft:red_sand" ||
           n.ends_with("_sand") || n.ends_with("_sandstone");
}
bool isRedSandBlock(const void *block) {
    const auto n = nameOf(block);
    return n == "minecraft:red_sand" || n.find("red_sand") != std::string_view::npos ||
           n.find("badlands") != std::string_view::npos;
}
bool isColdBlock(const void *block) {
    const auto n = nameOf(block);
    return n == "minecraft:snow" || n == "minecraft:snow_layer" ||
           n == "minecraft:snow_block" || n == "minecraft:ice" ||
           n == "minecraft:packed_ice" || n == "minecraft:blue_ice" ||
           n == "minecraft:frosted_ice" || n == "minecraft:powder_snow";
}
bool blocksRainAt(void* region, const BlockPos& p, bool glassBlocks) {
    if (!valid(region) || !gGetBlock || !gIsSolid) return true;
    const void* block = gGetBlock(region, &p, 0);
    if (glassBlocks && isGlass(block)) return true;
    return gIsSolid(region, &p);
}

// 0 = wall/blocked, 1 = open lane under cover, 2 = lane reaches sky.
// The original uses Bedrock's precipitation heightmap; this target adapter
// approximates that query by checking the bounded vertical column above the
// lane cell. That limit is isolated here for easy replacement if a stable
// native heightmap accessor is found.
int laneState(void* region, const BlockPos& cell, bool glassBlocks) {
    if (!valid(region) || !gGetBlock || !gIsSolid) return 0;
    const LaneCacheKey key{cell.x, cell.y, cell.z, glassBlocks};
    const auto cached = gLaneStateCache.find(key);
    if (cached != gLaneStateCache.end()) return cached->second;

    const BlockPos above{cell.x, cell.y + 1, cell.z};
    const bool lowFree = !blocksRainAt(region, cell, glassBlocks);
    const bool highFree = !blocksRainAt(region, above, glassBlocks);
    int result = 0;
    if (lowFree || highFree) {
        const auto reachesSky = [&](const BlockPos& from) {
            for (int height = 1; height <= 8; ++height) {
                const BlockPos up{from.x, from.y + height, from.z};
                if (blocksRainAt(region, up, glassBlocks)) return false;
            }
            return true;
        };
        if ((lowFree && reachesSky(cell)) || (highFree && reachesSky(above))) result = 2;
        else result = 1;
    }
    gLaneStateCache.emplace(key, result);
    return result;
}
bool closesFace(void* region, const BlockPos& front) {
    if (!valid(region) || !gGetBlock || !gIsSolid) return true;
    const void* block = gGetBlock(region, &front, 0);
    return gIsSolid(region, &front) || isGlass(block);
}

int skyDistance(void* region, const GlassBlock& b, int face) {
    int nx = 0, nz = 0;
    switch (face) {
        case 0: nz = -1; break;
        case 1: nz = 1; break;
        case 2: nx = -1; break;
        default: nx = 1; break;
    }
    for (int distance = 1; distance <= 8; ++distance) {
        const BlockPos cell{b.x + nx * distance, b.y, b.z + nz * distance};
        if (distance == 1 && closesFace(region, cell)) return 9;
        const int lane = laneState(region, cell, true);
        if (lane == 2) return distance;
        if (lane == 0) return 9;
    }
    return 9;
}

bool topReceivesRain(void* region, const GlassBlock& b) {
    if (!valid(region) || !gGetBlock || !gIsSolid || b.pane) return false;
    // Bedrock currently exposes no verified precipitation-heightmap accessor
    // through this hook profile. A bounded vertical occlusion probe is used
    // as the conservative adapter, not represented as an exact heightmap read.
    for (int height = 1; height <= 8; ++height) {
        const BlockPos above{b.x, b.y + height, b.z};
        if (gIsSolid(region, &above)) return false;
    }
    return true;
}

int rainTopFilmIndex(const GlassBlock& b) {
    // No optional wind provider is currently bridged. The Java default
    // top-way fallback is used (north), retaining its four-by-four hashing.
    const int along = -b.z;
    const int row = b.x;
    std::uint32_t h = static_cast<std::uint32_t>(row) * 668265261U;
    h ^= h >> 15U;
    const auto floor4 = [](int value) {
        const int remainder = value % 4;
        return remainder < 0 ? remainder + 4 : remainder;
    };
    return floor4(row) * 4 + floor4(along + static_cast<int>(h));
}

bool faceReceivesWeather(void* region, const GlassBlock& b, int face) {
    int nx = 0, nz = 0;
    switch (face) {
        case 0: nz = -1; break;
        case 1: nz = 1; break;
        case 2: nx = -1; break;
        default: nx = 1; break;
    }
    const BlockPos front{b.x + nx, b.y, b.z + nz};
    if (closesFace(region, front)) return false;

    for (int distance = 1; distance <= 3; ++distance) {
        const BlockPos cell{front.x + nx * (distance - 1),
                            front.y,
                            front.z + nz * (distance - 1)};
        const int lane = laneState(region, cell, false);
        if (lane == 2) return true;
        if (lane == 0) return false;
    }
    return false;
}
void scanGlass(void *region, int cx, int cy, int cz, std::vector<GlassBlock> &out) {
    out.clear();
    if (!valid(region) || !gGetBlock) return;
    gLaneStateCache.clear();
    gLaneStateCache.reserve(1024);
    constexpr int r = 8, yr = 4;
    bool coldNearby = false, dryNearby = false, redSandNearby = false;
    out.reserve(160);
    const BlockPos center{cx, cy, cz};
    if (gGetBiome && gBiomeTemperature) {
        void *biome = gGetBiome(region, &center);
        if (valid(biome)) {
            const float temperature = gBiomeTemperature(biome, region, const_cast<BlockPos*>(&center));
            if (std::isfinite(temperature)) {
                coldNearby = temperature <= 0.15f;
                dryNearby = temperature >= 1.0f;
            }
            const auto &biomeName = field<std::string>(biome, 0x198);
            if (!biomeName.empty() && biomeName.size() < 128) {
                dryNearby = dryNearby || biomeName.find("desert") != std::string::npos ||
                            biomeName.find("savanna") != std::string::npos ||
                            biomeName.find("badlands") != std::string::npos;
                redSandNearby = biomeName.find("badlands") != std::string::npos;
            }
        }
    }
    for (int y = cy - yr; y <= cy + yr; ++y)
        for (int z = cz - r; z <= cz + r; ++z)
            for (int x = cx - r; x <= cx + r; ++x) {
                const BlockPos p{x, y, z};
                const void *b = gGetBlock(region, &p, 0);
                if (isColdBlock(b)) coldNearby = true;
                if (isSandBlock(b)) dryNearby = true;
                if (isRedSandBlock(b)) redSandNearby = true;
                if (!isGlass(b)) continue;
                const bool pane = isPane(b);
                bool alongX = true, alongZ = true;
                if (pane) {
                    const BlockPos xm{x-1,y,z}, xp{x+1,y,z}, zm{x,y,z-1}, zp{x,y,z+1};
                    const bool xLink = isGlass(gGetBlock(region,&xm,0)) ||
                                       isGlass(gGetBlock(region,&xp,0)) ||
                                       (gIsSolid && (gIsSolid(region,&xm) || gIsSolid(region,&xp)));
                    const bool zLink = isGlass(gGetBlock(region,&zm,0)) ||
                                       isGlass(gGetBlock(region,&zp,0)) ||
                                       (gIsSolid && (gIsSolid(region,&zm) || gIsSolid(region,&zp)));
                    alongX = xLink || (!xLink && !zLink);
                    alongZ = zLink || (!xLink && !zLink);
                }
                GlassBlock entry{x, y, z, pane, alongX, alongZ, {}};
                if (gGetBiome && gBiomeTemperature) {
                    void *localBiome = gGetBiome(region, &p);
                    if (valid(localBiome)) {
                        // Current LeviLamina Bedrock Biome layout: mRain follows
                        // mMapWaterTransparency at byte offset 0x38. This field
                        // distinguishes biomes with precipitation from dry ones.
                        entry.precipitationAllowed = field<bool>(localBiome, 0x38);
                        const float localTemperature = gBiomeTemperature(localBiome, region, const_cast<BlockPos*>(&p));
                        if (std::isfinite(localTemperature)) {
                            entry.cold = entry.precipitationAllowed && localTemperature <= 0.15f;
                            entry.dry = localTemperature >= 1.0f;
                        }
                        const auto &localName = field<std::string>(localBiome, 0x198);
                        if (!localName.empty() && localName.size() < 128) {
                            entry.dry = entry.dry || localName.find("desert") != std::string::npos ||
                                localName.find("savanna") != std::string::npos ||
                                localName.find("badlands") != std::string::npos;
                            entry.redSand = localName.find("badlands") != std::string::npos;
                        }
                    }
                }
                entry.topRainExposed = topReceivesRain(region, entry);
                std::array<int,4> sideSkyDistance{9,9,9,9};
                for(int face=0;face<4;++face) {
                    if(pane && ((face<2&&!alongX)||(face>=2&&!alongZ))) continue;
                    sideSkyDistance[face]=skyDistance(region,entry,face);
                    entry.weatherExposed[face]=faceReceivesWeather(region,entry,face);
                }
                for(int face=0;face<4;++face) {
                    if(pane && ((face<2&&!alongX)||(face>=2&&!alongZ))) continue;
                    entry.exterior[face]=sideSkyDistance[face]<=8 &&
                        sideSkyDistance[face]<=sideSkyDistance[face^1];
                }
                coldNearby = coldNearby || entry.cold;
                dryNearby = dryNearby || entry.dry;
                redSandNearby = redSandNearby || entry.redSand;
                out.push_back(entry);
            }
    gColdBiomeHint.store(coldNearby, std::memory_order_release);
    gDryBiomeHint.store(dryNearby, std::memory_order_release);
    gRedSandHint.store(redSandNearby, std::memory_order_release);
    gHighAltitudeHint.store(cy >= 120, std::memory_order_release);
    std::sort(out.begin(), out.end(), [=](const GlassBlock &a, const GlassBlock &b) {
        auto d2 = [=](const GlassBlock &p) {
            const int dx=p.x-cx, dy=p.y-cy, dz=p.z-cz;
            return dx*dx+dy*dy+dz*dz;
        };
        return d2(a) < d2(b);
    });
    if (out.size() > 112) out.resize(112);
}
uint32_t hash32(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15;
    x *= 0x846ca68bU; x ^= x >> 16; return x;
}
float random01(uint32_t x) { return static_cast<float>(hash32(x)&0x00ffffffU)/16777215.0f; }
using PixelCanvas = std::vector<uint32_t>;
struct RainDropPixel { float x, y, radius, trail; bool alive; };

uint32_t rgba(int r,int g,int b,int a) {
    return (static_cast<uint32_t>(std::clamp(a,0,255))<<24) |
           (static_cast<uint32_t>(std::clamp(r,0,255))<<16) |
           (static_cast<uint32_t>(std::clamp(g,0,255))<<8) |
            static_cast<uint32_t>(std::clamp(b,0,255));
}
void putPixel(PixelCanvas &canvas,int size,int x,int y,uint32_t color) {
    if(x<0||y<0||x>=size||y>=size) return;
    auto &dst=canvas[static_cast<size_t>(y)*size+x];
    if((color>>24)>(dst>>24)) dst=color;
}

int floorMod(int value, int modulus) {
    const int result = value % modulus;
    return result < 0 ? result + modulus : result;
}

float amountFactor(int amount) {
    switch (std::clamp(amount, 0, 3)) {
        case 0: return 0.0f;
        case 1: return 0.5f;
        case 3: return 1.7f;
        default: return 1.0f;
    }
}

float dustAmountFactor(int amount) {
    switch (std::clamp(amount, 0, 3)) {
        case 0: return 0.0f;
        case 1: return 0.5f;
        case 3: return 1.4f;
        default: return 1.0f;
    }
}

// These addresses reproduce FilmSprites.rainIndex()/snowIndex() from
// Weather Glass 0.6.3. The returned index selects one 16/32/64 square tile
// from a persistent 4-block-tall simulation strip.
int rainFilmIndex(const GlassBlock& b, int face) {
    const int directionId = face + 2; // NORTH, SOUTH, WEST, EAST
    int along = 0;
    int plane = 0;
    switch (face) {
        case 0: along = b.x;  plane = b.z;  break; // NORTH, clockwise is +X
        case 1: along = -b.x; plane = b.z;  break; // SOUTH, clockwise is -X
        case 2: along = -b.z; plane = b.x;  break; // WEST, clockwise is -Z
        default:along = b.z;  plane = b.x;  break; // EAST, clockwise is +Z
    }
    std::uint32_t wall = static_cast<std::uint32_t>(plane) * 0x1F1F1F1FU ^
        static_cast<std::uint32_t>(directionId + 1) * 668265261U;
    wall ^= wall >> 15U;
    wall *= 739982445U;
    wall ^= wall >> 12U;
    wall >>= 8U; // FilmSprites.wall() returns the mixed hash shifted by eight.
    const int panel = static_cast<int>(wall & 1U); // no external wind provider
    const int strip = panel * 4 + floorMod(along + static_cast<int>(wall >> 1U), 4);
    const int row = floorMod(-b.y + static_cast<int>(wall >> 3U), 4);
    return strip * 4 + row;
}

int snowFilmIndex(const GlassBlock& b, int face) {
    const int directionId = face + 2;
    std::uint32_t column = static_cast<std::uint32_t>(b.x) * 0x1F1F1F1FU ^
        static_cast<std::uint32_t>(b.z) * 1540483477U ^
        static_cast<std::uint32_t>(directionId + 1) * 668265261U;
    column ^= column >> 15U;
    column *= 739982445U;
    column ^= column >> 12U;
    const int strip = static_cast<int>((column >> 8U) & 7U);
    const int row = floorMod(-b.y, 4);
    return strip * 4 + row;
}

int windowEdgeMask(void* region, const GlassBlock& b, int face) {
    if (!valid(region) || !gGetBlock) return 0;
    const auto hasGlass = [&](int dx, int dy, int dz) {
        const BlockPos p{b.x + dx, b.y + dy, b.z + dz};
        return isGlass(gGetBlock(region, &p, 0));
    };
    int mask = 0;
    if (!hasGlass(0, 1, 0)) mask |= sim::patterns::FrostTop;
    if (!hasGlass(0, -1, 0)) mask |= sim::patterns::FrostBottom;
    switch (face) {
        case 0: // NORTH: left=WEST, right=EAST
            if (!hasGlass(-1, 0, 0)) mask |= sim::patterns::FrostLeft;
            if (!hasGlass(1, 0, 0)) mask |= sim::patterns::FrostRight;
            break;
        case 1: // SOUTH: left=EAST, right=WEST
            if (!hasGlass(1, 0, 0)) mask |= sim::patterns::FrostLeft;
            if (!hasGlass(-1, 0, 0)) mask |= sim::patterns::FrostRight;
            break;
        case 2: // WEST: left=SOUTH, right=NORTH
            if (!hasGlass(0, 0, 1)) mask |= sim::patterns::FrostLeft;
            if (!hasGlass(0, 0, -1)) mask |= sim::patterns::FrostRight;
            break;
        default: // EAST: left=NORTH, right=SOUTH
            if (!hasGlass(0, 0, -1)) mask |= sim::patterns::FrostLeft;
            if (!hasGlass(0, 0, 1)) mask |= sim::patterns::FrostRight;
            break;
    }
    return mask;
}

void blitStrip(PixelCanvas& canvas, int targetSize,
               const std::vector<std::uint8_t>& source, int sourceSize,
               int tileIndex) {
    if (targetSize <= 0 || sourceSize <= 0) return;
    const int strip = tileIndex / 4;
    const int row = tileIndex % 4;
    const int stripHeight = sourceSize * 4;
    const std::size_t expected = static_cast<std::size_t>(sourceSize) *
                                 static_cast<std::size_t>(stripHeight) * 4U;
    (void)strip;
    if (source.size() < expected) return;
    for (int y = 0; y < targetSize; ++y) {
        const int sourceY = row * sourceSize +
            std::min(sourceSize - 1, y * sourceSize / targetSize);
        for (int x = 0; x < targetSize; ++x) {
            const int sourceX = std::min(sourceSize - 1, x * sourceSize / targetSize);
            const std::size_t offset = (static_cast<std::size_t>(sourceY) *
                static_cast<std::size_t>(sourceSize) + static_cast<std::size_t>(sourceX)) * 4U;
            const int alpha = source[offset + 3];
            if (alpha == 0) continue;
            putPixel(canvas, targetSize, x, y,
                rgba(source[offset], source[offset + 1], source[offset + 2], alpha));
        }
    }
}

void blitSquare(PixelCanvas& canvas, int targetSize,
                const std::vector<std::uint8_t>& source, int sourceSize) {
    const std::size_t expected = static_cast<std::size_t>(sourceSize) *
                                 static_cast<std::size_t>(sourceSize) * 4U;
    if (sourceSize <= 0 || source.size() < expected) return;
    for (int y = 0; y < targetSize; ++y) {
        const int sourceY = std::min(sourceSize - 1, y * sourceSize / targetSize);
        for (int x = 0; x < targetSize; ++x) {
            const int sourceX = std::min(sourceSize - 1, x * sourceSize / targetSize);
            const std::size_t offset = (static_cast<std::size_t>(sourceY) *
                static_cast<std::size_t>(sourceSize) + static_cast<std::size_t>(sourceX)) * 4U;
            const int alpha = source[offset + 3];
            if (alpha == 0) continue;
            putPixel(canvas, targetSize, x, y,
                rgba(source[offset], source[offset + 1], source[offset + 2], alpha));
        }
    }
}

void advanceSurfaceSimulation(int64_t now, float rain, float snow,
                              int rainAmount, int snowAmount,
                              int rainDetail, int snowDetail, int style) {
    const int rainPixels = 16 << std::clamp(rainDetail, 0, 2);
    const int snowPixels = 16 << std::clamp(snowDetail, 0, 2);
    if (!gRainSurface || gRainSurfacePixels != rainPixels) {
        gRainSurface = std::make_unique<sim::RainSurface>(rainPixels);
        gRainSurfacePixels = rainPixels;
        gSurfaceAccumulatorMs = 0;
    }
    if (!gTopRainSurface || gTopRainSurfacePixels != rainPixels) {
        gTopRainSurface = std::make_unique<sim::RainSurface>(rainPixels, true);
        gTopRainSurfacePixels = rainPixels;
        gSurfaceAccumulatorMs = 0;
    }
    if (!gSnowSurface || gSnowSurfacePixels != snowPixels) {
        gSnowSurface = std::make_unique<sim::SnowSurface>(snowPixels);
        gSnowSurfacePixels = snowPixels;
        gSurfaceAccumulatorMs = 0;
    }
    if (gSurfaceLastUpdateMs == 0) gSurfaceLastUpdateMs = now - 50;
    const int64_t elapsed = std::clamp<int64_t>(now - gSurfaceLastUpdateMs, 0, 250);
    gSurfaceLastUpdateMs = now;
    gSurfaceAccumulatorMs = std::min<int64_t>(gSurfaceAccumulatorMs + elapsed, 500);
    while (gSurfaceAccumulatorMs >= 50) {
        const bool snowing = snow > 0.05f;
        const int weatherMode = std::clamp(gWeatherMode.load(std::memory_order_acquire), 0, 3);
        const float coldFrostTarget =
            (weatherMode == 2 || (weatherMode == 0 && snowing)) ? 1.0f : 0.7f;
        const float warmFrostTarget = weatherMode == 2 ? 1.0f : 0.45f;
        const float ledgeTarget = (weatherMode == 2 ||
            (weatherMode == 0 && snowing && gColdBiomeHint.load(std::memory_order_acquire))) ? 1.0f : 0.0f;
        const bool dryArea = gDryBiomeHint.load(std::memory_order_acquire);
        const float dust = std::clamp(
            gDustLevel.load(std::memory_order_acquire) * dustAmountFactor(gDustAmount.load(std::memory_order_acquire)),
            0.0f, 1.0f);
        const float dustTarget = weatherMode == 3 ? 1.0f :
            (weatherMode == 0 && dryArea && dust > 0.05f ? std::min(1.0f, 0.5f * dust) : 0.0f);

        if (!gFilmDynamicsInitialized) {
            gFrostColdValue.store(coldFrostTarget, std::memory_order_release);
            gFrostWarmValue.store(warmFrostTarget, std::memory_order_release);
            gSnowLedgeValue.store(ledgeTarget, std::memory_order_release);
            gDustFilmValue.store(dustTarget, std::memory_order_release);
            gFilmDynamicsInitialized = true;
        } else {
            const auto approach = [](float value, float target, float rise, float fall) {
                return value < target ? std::min(target, value + rise)
                                      : std::max(target, value - fall);
            };
            gFrostColdValue.store(approach(gFrostColdValue.load(std::memory_order_relaxed),
                coldFrostTarget, 5.5555557e-4f, 3.3333333e-4f), std::memory_order_release);
            gFrostWarmValue.store(approach(gFrostWarmValue.load(std::memory_order_relaxed),
                warmFrostTarget, 5.5555557e-4f, 3.3333333e-4f), std::memory_order_release);
            gSnowLedgeValue.store(approach(gSnowLedgeValue.load(std::memory_order_relaxed),
                ledgeTarget, 8.3333335e-4f, 2.0833334e-4f), std::memory_order_release);
            gDustFilmValue.store(approach(gDustFilmValue.load(std::memory_order_relaxed),
                dustTarget, 8.3333335e-4f, 2.7777778e-4f), std::memory_order_release);
        }

        sim::RainSurfaceConfig rainConfig;
        rainConfig.intensity = std::clamp(rain, 0.0f, 1.4f);
        rainConfig.amount = amountFactor(rainAmount);
        rainConfig.style = style == 1 ? sim::RainStyle::Streaks : sim::RainStyle::Drops;
        rainConfig.usedSides = 8;
        rainConfig.sideShare = {1.0f, 1.0f, 1.0f, 1.0f};
        rainConfig.sideLean = {0.0f, 0.0f, 0.0f, 0.0f};
        (void)gRainSurface->tick(rainConfig);
        rainConfig.usedSides = 4;
        rainConfig.style = sim::RainStyle::Drops;
        (void)gTopRainSurface->tick(rainConfig);
        (void)gSnowSurface->tick(std::clamp(snow, 0.0f, 1.4f), amountFactor(snowAmount));
        gSurfaceAccumulatorMs -= 50;
    }
}

Vec3 pixelWorldPoint(const GlassBlock &b,int face,float u,float v) {
    constexpr float eps=0.007f;
    const float y=b.y+v;
    if(face<2) {
        const float z=b.pane?b.z+0.5f+(face==0?-eps:eps):
                       b.z+(face==0?-eps:1.0f+eps);
        return {b.x+u,y,z};
    }
    const float x=b.pane?b.x+0.5f+(face==2?-eps:eps):
                   b.x+(face==2?-eps:1.0f+eps);
    return {x,y,b.z+u};
}
void appendPixelQuads(const GlassBlock &b,int face,int size,const PixelCanvas &canvas,
                      float cx,float cy,float cz,std::vector<PixelQuad> &out,size_t cap) {
    for(int y=0;y<size&&out.size()<cap;++y) {
        for(int x=0;x<size&&out.size()<cap;++x) {
            const uint32_t color=canvas[static_cast<size_t>(y)*size+x];
            if((color>>24)==0) continue;
            const float u0=static_cast<float>(x)/size;
            const float u1=static_cast<float>(x+1)/size;
            const float v1=1.0f-static_cast<float>(y)/size;
            const float v0=1.0f-static_cast<float>(y+1)/size;
            Vec3 a=pixelWorldPoint(b,face,u0,v1);
            Vec3 d=pixelWorldPoint(b,face,u1,v1);
            Vec3 c=pixelWorldPoint(b,face,u1,v0);
            Vec3 p=pixelWorldPoint(b,face,u0,v0);
            a.x-=cx;a.y-=cy;a.z-=cz;
            d.x-=cx;d.y-=cy;d.z-=cz;
            c.x-=cx;c.y-=cy;c.z-=cz;
            p.x-=cx;p.y-=cy;p.z-=cz;
            // Keep the same exterior-world plane, but face its winding
            // toward the camera so it remains visible through the glass
            // from either the indoor or outdoor side.
            const float plane=(face<2)
                ? b.z+(b.pane?0.5f:(face==0?0.0f:1.0f))
                : b.x+(b.pane?0.5f:(face==2?0.0f:1.0f));
            const bool reverse=(face<2)?(cz<plane):(cx>plane);
            if(reverse) out.push_back({a,d,c,p,color});
            else out.push_back({a,p,c,d,color});
        }
    }
}
void appendTopPixelQuads(const GlassBlock& b, int size, const PixelCanvas& canvas,
                           float cx, float cy, float cz,
                           std::vector<PixelQuad>& out, size_t cap) {
    const float plane = static_cast<float>(b.y + 1) + 0.008f;
    for (int y = 0; y < size && out.size() < cap; ++y) {
        for (int x = 0; x < size && out.size() < cap; ++x) {
            const uint32_t color = canvas[static_cast<size_t>(y) * size + x];
            if ((color >> 24) == 0) continue;
            const float u0 = static_cast<float>(x) / size;
            const float u1 = static_cast<float>(x + 1) / size;
            const float v1 = 1.0f - static_cast<float>(y) / size;
            const float v0 = 1.0f - static_cast<float>(y + 1) / size;
            Vec3 a{b.x + u0 - cx, plane - cy, b.z + v1 - cz};
            Vec3 d{b.x + u1 - cx, plane - cy, b.z + v1 - cz};
            Vec3 c{b.x + u1 - cx, plane - cy, b.z + v0 - cz};
            Vec3 p{b.x + u0 - cx, plane - cy, b.z + v0 - cz};
            // Wind the top film toward the current camera side.
            if (cy >= static_cast<float>(b.y + 1)) {
                out.push_back({a, d, c, p, color});
            } else {
                out.push_back({a, p, c, d, color});
            }
        }
    }
}

void drawPixelQuads(void *ctx,void *tess,void *mat,const std::vector<PixelQuad> &quads) {
    if(quads.empty()) return;
    gTessBegin(tess,nullptr,1,static_cast<int>(quads.size()*4),0);
    for(const auto &q:quads) {
        const uint32_t c=q.color;
        gTessColor(tess,((c>>16)&255)/255.0f,((c>>8)&255)/255.0f,
                   (c&255)/255.0f,((c>>24)&255)/255.0f);
        gTessVertex(tess,q.a.x,q.a.y,q.a.z);
        gTessVertex(tess,q.b.x,q.b.y,q.b.z);
        gTessVertex(tess,q.c.x,q.c.y,q.c.z);
        gTessVertex(tess,q.d.x,q.d.y,q.d.z);
    }
    alignas(8) char meshData[0x58]{};
    gRenderMesh(ctx,tess,mat,meshData);
}

class ShaderColorGuard {
public:
    explicit ShaderColorGuard(void *ctx) {
        if(!valid(ctx)) return;
        mHolder=*reinterpret_cast<std::byte **>(reinterpret_cast<uintptr_t>(ctx)+0x30);
        if(!valid(mHolder)) return;
        std::memcpy(mSaved.data(),mHolder,sizeof(mSaved));
        const std::array<float,4> white{1.f,1.f,1.f,1.f};
        std::memcpy(mHolder,white.data(),sizeof(white));
        mHolder[0x10]=std::byte{1};
    }
    ~ShaderColorGuard() {
        if(!mHolder) return;
        std::memcpy(mHolder,mSaved.data(),sizeof(mSaved));
        mHolder[0x10]=std::byte{1};
    }
    explicit operator bool() const { return mHolder!=nullptr; }
private:
    std::byte *mHolder=nullptr;
    std::array<float,4> mSaved{};
};
void drawGlass(void *renderer,void *ctx) {
    auto *mod=gMod.load(std::memory_order_acquire);
    if(!mod || !mod->isEnabled() || !valid(renderer) || !valid(ctx) ||
       !valid(gLocalPlayer.load(std::memory_order_acquire)) ||
       !gTessBegin || !gTessColor || !gTessVertex || !gRenderMesh || !gGetBlock) return;

    const int64_t now=clockMs();
    const int64_t wet=gLastWetMs.load(std::memory_order_acquire);
    const int64_t snowWet=gLastSnowMs.load(std::memory_order_acquire);
    const float wetFade=wet>0?std::clamp(1.0f-static_cast<float>(now-wet)/30000.0f,0.0f,1.0f):0.0f;
    const float snowFade=snowWet>0?std::clamp(1.0f-static_cast<float>(now-snowWet)/60000.0f,0.0f,1.0f):0.0f;
    const float rainStrength=std::max(gRainLevel.load(std::memory_order_acquire),wetFade*0.58f);
    const float snowStrength=std::max(gSnowLevel.load(std::memory_order_acquire),snowFade*0.68f);
    const float dustStrength=gDustFilmValue.load(std::memory_order_acquire);
    const bool cold=gColdBiomeHint.load(std::memory_order_acquire) ||
                    gHighAltitudeHint.load(std::memory_order_acquire);
    const float frostStrength=std::max(gFrostColdValue.load(std::memory_order_acquire),
                                       gFrostWarmValue.load(std::memory_order_acquire));
    const int rainAmount=std::clamp(gDropAmount.load(std::memory_order_acquire),0,3);
    const int snowAmount=std::clamp(gSnowAmount.load(std::memory_order_acquire),0,3);
    const int dustAmount=std::clamp(gDustAmount.load(std::memory_order_acquire),0,3);
    const int rainDetail=std::clamp(gRainDetail.load(std::memory_order_acquire),0,2);
    const int snowDetail=std::clamp(gSnowDetail.load(std::memory_order_acquire),0,2);
    const int dustDetail=std::clamp(gDustDetail.load(std::memory_order_acquire),0,2);
    const int style=std::clamp(gDropStyle.load(std::memory_order_acquire),0,1);

    void *player=gLocalPlayer.load(std::memory_order_acquire);
    if(!valid(player)) return;
    void *state=field<void *>(player,0x230);
    void *dimension=field<void *>(player,0x1E0);
    if(!valid(state)||!valid(dimension)) return;
    const Vec3 pos=field<Vec3>(state,0);
    if(!std::isfinite(pos.x)||!std::isfinite(pos.y)||!std::isfinite(pos.z)) return;
    void *region=field<void *>(dimension,0xD0);
    if(!valid(region)) return;

    const bool regionChanged = gLastGlassRegion != nullptr && region != gLastGlassRegion;
    if (regionChanged) {
        gGlassCache.clear();
        gLastGlassScan = {};
        gLastGlassX = gLastGlassY = gLastGlassZ = std::numeric_limits<int>::min();
        gRainSurface.reset();
        gTopRainSurface.reset();
        gSnowSurface.reset();
        gRainSurfacePixels = 0;
        gTopRainSurfacePixels = 0;
        gSnowSurfacePixels = 0;
        gSurfaceLastUpdateMs = 0;
        gSurfaceAccumulatorMs = 0;
        gFrostColdValue.store(0.7f,std::memory_order_release);
        gFrostWarmValue.store(0.45f,std::memory_order_release);
        gSnowLedgeValue.store(0.0f,std::memory_order_release);
        gDustFilmValue.store(0.0f,std::memory_order_release);
        gFilmDynamicsInitialized = false;
    }
    gLastGlassRegion = region;

    // Surface simulation is advanced after world/dimension identity has been
    // validated, preventing state from leaking into another world.
    advanceSurfaceSimulation(now,
        gRainLevel.load(std::memory_order_acquire),
        gSnowLevel.load(std::memory_order_acquire),
        rainAmount, snowAmount, rainDetail, snowDetail, style);

    void *rendererPlayer=field<void *>(renderer,0x440);
    if(!valid(rendererPlayer)) return;
    const Vec3 camera=field<Vec3>(rendererPlayer,0x61C);
    if(!std::isfinite(camera.x)||!std::isfinite(camera.y)||!std::isfinite(camera.z)) return;
    void *tess=field<void *>(ctx,0xB0);
    if(!valid(tess)) return;
    auto *material=reinterpret_cast<std::byte *>(rendererPlayer)+0x1090;
    if(!valid(field<void *>(material,0))) return;

    auto& glass = gGlassCache;
    const int x=static_cast<int>(std::floor(pos.x)),y=static_cast<int>(std::floor(pos.y)),z=static_cast<int>(std::floor(pos.z));
    const auto scanTime=std::chrono::steady_clock::now();
    const bool moved=std::abs(static_cast<long long>(x)-gLastGlassX)>=3||
                    std::abs(static_cast<long long>(y)-gLastGlassY)>=3||
                    std::abs(static_cast<long long>(z)-gLastGlassZ)>=3;
    const bool firstScan=gLastGlassScan.time_since_epoch().count()==0;
    if(firstScan||moved||scanTime-gLastGlassScan>std::chrono::milliseconds(300)) {
        scanGlass(region,x,y,z,glass);
        gLastGlassX=x;gLastGlassY=y;gLastGlassZ=z;gLastGlassScan=scanTime;
    }
    if(glass.empty()) return;

    const int weatherMode=std::clamp(gWeatherMode.load(std::memory_order_acquire),0,3);

    int maxDetail=-1;
    if(rainAmount>0 && ((gRainSurface && gRainSurface->count()>0) ||
                        (gTopRainSurface && gTopRainSurface->count()>0)))
        maxDetail=std::max(maxDetail,rainDetail);
    if(snowAmount>0 && gSnowSurface && gSnowSurface->count()>0)
        maxDetail=std::max(maxDetail,snowDetail);
    if((snowStrength>0.02f||frostStrength>0.02f)&&snowAmount>0)
        maxDetail=std::max(maxDetail,snowDetail);
    if(dustStrength>0.02f&&dustAmount>0) maxDetail=std::max(maxDetail,dustDetail);
    if(cold&&gBreathEnabled.load(std::memory_order_acquire)) maxDetail=std::max(maxDetail,snowDetail);
    if(maxDetail<0) return;
    const int canvasSize=16<<maxDetail;
    static thread_local std::vector<PixelQuad> quads;
    quads.clear();
    if(quads.capacity()<std::min<size_t>(glass.size()*100,12000))
        quads.reserve(std::min<size_t>(glass.size()*100,12000));
    struct BreathMark { float u; float v; int64_t seen; };
    static std::unordered_map<uint64_t,BreathMark> breathMarks;
    if (regionChanged) breathMarks.clear();

    const bool snowActive=gSnowLevel.load(std::memory_order_acquire)>0.02f;
    const int snowPixels=16<<snowDetail;
    const int dustPixels=16<<dustDetail;
    static thread_local std::vector<std::uint8_t> frostPixels;
    static thread_local std::vector<std::uint8_t> dustPixelsBuffer;
    static thread_local PixelCanvas canvas;
    for(const auto &b:glass) {
        std::array<bool,4> exterior{};
        for(int face=0;face<4;++face) {
            if(b.pane && ((face<2&&!b.paneAlongX)||(face>=2&&!b.paneAlongZ))) continue;
            exterior[face]=b.exterior[face];
        }
        for(int face=0;face<4;++face) {
            if(b.pane && ((face<2&&!b.paneAlongX)||(face>=2&&!b.paneAlongZ))) continue;
            const int opposite=face^1;
            const bool outsideFace=exterior[face];
            const bool insideWindowFace=!outsideFace && exterior[opposite] &&
                gFrostInside.load(std::memory_order_acquire);
            if(!outsideFace&&!insideWindowFace) continue;

            canvas.assign(static_cast<size_t>(canvasSize)*canvasSize,0);
            const int edgeMask=windowEdgeMask(region,b,face);

            // Rain is simulated persistently across a four-block surface and
            // cropped exactly like the original 64-sprite atlas indexing.
            const bool localCold = weatherMode==2 ||
                (weatherMode==0 && b.precipitationAllowed && b.cold);
            const bool localDry = weatherMode==3 || (weatherMode==0 && b.dry);
            const float localRainStrength =
                (weatherMode==1 || (weatherMode==0 && b.precipitationAllowed &&
                                    !b.cold && !b.redSand))
                    ? rainStrength : 0.0f;
            const float localSnowStrength = localCold ? snowStrength : 0.0f;
            const float localDustStrength = localDry ? dustStrength : 0.0f;
            const float localFrostStrength = localCold
                ? gFrostColdValue.load(std::memory_order_acquire)
                : gFrostWarmValue.load(std::memory_order_acquire);
            const float faceFrost=(outsideFace||insideWindowFace)?localFrostStrength:0.0f;

            if(outsideFace && b.weatherExposed[face] && localRainStrength>0.02f && rainAmount>0 && gRainSurface && gRainSurface->count()>0) {
                const int index=rainFilmIndex(b,face);
                const auto& strip=gRainSurface->pixels(index/4);
                blitStrip(canvas,canvasSize,strip,gRainSurface->width(),index);
            }

            const float plane=(face==0)?(b.z+(b.pane?0.5f:0.0f)):
                              (face==1)?(b.z+(b.pane?0.5f:1.0f)):
                              (face==2)?(b.x+(b.pane?0.5f:0.0f)):
                                        (b.x+(b.pane?0.5f:1.0f));
            bool cameraOnFace=false;
            float planeDistance=0.0f,localU=0.0f,localV=camera.y-b.y;
            if(face<2) {
                planeDistance=std::abs(camera.z-plane);
                cameraOnFace=(face==0)?camera.z<plane:camera.z>plane;
                localU=camera.x-b.x;
            } else {
                planeDistance=std::abs(camera.x-plane);
                cameraOnFace=(face==2)?camera.x<plane:camera.x>plane;
                localU=camera.z-b.z;
            }

            if(outsideFace && b.weatherExposed[face] && localSnowStrength>0.02f && snowAmount>0 && gSnowSurface && gSnowSurface->count()>0) {
                const int index=snowFilmIndex(b,face);
                const auto& strip=gSnowSurface->pixels(index/4);
                blitStrip(canvas,canvasSize,strip,gSnowSurface->width(),index);
            }

            // Frost is a static edge-mask texture, independent of the moving
            // rain engine and snowflake lifetime.
            if(snowAmount>0 && (localSnowStrength>0.02f || faceFrost>0.02f)) {
                if (insideWindowFace) {
                    sim::patterns::drawFog(
                        frostPixels, snowPixels, edgeMask,
                        faceFrost, 0,
                        gFogOpacity.load(std::memory_order_acquire),
                        gFogWhiteness.load(std::memory_order_acquire));
                } else {
                    // The original outside frost uses the static four-edge
                    // mask, with no per-frame random wobble.
                    sim::patterns::drawFrost(
                        frostPixels, snowPixels, edgeMask,
                        std::clamp(faceFrost,0.0f,1.0f),
                        localCold ? gSnowLedgeValue.load(std::memory_order_acquire) : 0.0f,
                        0, false);
                }
                blitSquare(canvas,canvasSize,frostPixels,snowPixels);
            }

            if(outsideFace && b.weatherExposed[face] && dustAmount>0 && localDustStrength>0.02f) {
                sim::patterns::drawDust(dustPixelsBuffer,dustPixels,edgeMask,
                    std::clamp(localDustStrength,0.0f,1.0f),b.redSand);
                blitSquare(canvas,canvasSize,dustPixelsBuffer,dustPixels);
            }

            // Breath only fogs the room-facing side of an exterior window.
            if(insideWindowFace&&localCold&&gBreathEnabled.load(std::memory_order_acquire)&&
               cameraOnFace&&planeDistance<1.10f&&localU>=-0.10f&&localU<=1.10f&&
               localV>=-0.10f&&localV<=1.10f) {
                const uint64_t key=(static_cast<uint64_t>(static_cast<uint32_t>(b.x))<<32) ^
                    (static_cast<uint64_t>(static_cast<uint32_t>(b.y))*0x9e3779b97f4a7c15ULL) ^
                    (static_cast<uint64_t>(static_cast<uint32_t>(b.z))*0xbf58476d1ce4e5b9ULL) ^
                    static_cast<uint64_t>(face);
                breathMarks[key]={std::clamp(localU,0.0f,1.0f),std::clamp(localV,0.0f,1.0f),now};
            }
            if(insideWindowFace&&localCold&&gBreathEnabled.load(std::memory_order_acquire)) {
                const uint64_t key=(static_cast<uint64_t>(static_cast<uint32_t>(b.x))<<32) ^
                    (static_cast<uint64_t>(static_cast<uint32_t>(b.y))*0x9e3779b97f4a7c15ULL) ^
                    (static_cast<uint64_t>(static_cast<uint32_t>(b.z))*0xbf58476d1ce4e5b9ULL) ^
                    static_cast<uint64_t>(face);
                auto it=breathMarks.find(key);
                if(it!=breathMarks.end()&&now-it->second.seen<5000) {
                    const float fade=1.0f-static_cast<float>(now-it->second.seen)/5000.0f;
                    const float cx=it->second.u*canvasSize;
                    const float cy=(1.0f-it->second.v)*canvasSize;
                    const float radius=canvasSize*0.17f;
                    const int minX=std::max(0,static_cast<int>(cx-radius));
                    const int maxX=std::min(canvasSize-1,static_cast<int>(cx+radius));
                    const int minY=std::max(0,static_cast<int>(cy-radius*0.65f));
                    const int maxY=std::min(canvasSize-1,static_cast<int>(cy+radius*0.65f));
                    for(int py=minY;py<=maxY;++py) for(int px=minX;px<=maxX;++px) {
                        const float nx=(px-cx)/radius, ny=(py-cy)/(radius*0.65f);
                        const float d=nx*nx+ny*ny;
                        if(d<1.0f) putPixel(canvas,canvasSize,px,py,
                            rgba(220,235,242,static_cast<int>((1.0f-d)*72.0f*fade)));
                    }
                }
            }
            appendPixelQuads(b,face,canvasSize,canvas,camera.x,camera.y,camera.z,quads,12000);
            if(quads.size()>=12000) break;
        }

        // Horizontal full-glass tops use the original separate flat RainSurface
        // and rainTopIndex mapping. Panes are excluded until their real top
        // model geometry can be described.
        const bool topRainAllowed = weatherMode==1 ||
            (weatherMode==0 && b.precipitationAllowed && !b.cold && !b.redSand);
        if(b.topRainExposed && !b.pane && topRainAllowed &&
           rainStrength>0.02f && rainAmount>0 &&
           gTopRainSurface && gTopRainSurface->count()>0 && quads.size()<12000) {
            canvas.assign(static_cast<size_t>(canvasSize)*canvasSize,0);
            const int index=rainTopFilmIndex(b);
            const auto& strip=gTopRainSurface->pixels(index/4);
            blitStrip(canvas,canvasSize,strip,gTopRainSurface->width(),index);
            appendTopPixelQuads(b,canvasSize,canvas,camera.x,camera.y,camera.z,quads,12000);
        }
        if(quads.size()>=12000) break;
    }
    for(auto it=breathMarks.begin();it!=breathMarks.end();) {
        if(now-it->second.seen>10000) it=breathMarks.erase(it);
        else ++it;
    }
    if(quads.empty()) return;
    ShaderColorGuard colorGuard(ctx);
    if(!colorGuard) return;
    drawPixelQuads(ctx,tess,material,quads);
}
void renderDetour(void *renderer,void *ctx,void *view) {
    if(gOriginalRender) gOriginalRender(renderer,ctx,view);
    drawGlass(renderer,ctx);
}
} // namespace

WeatherGlassMod &WeatherGlassMod::instance() {
    static WeatherGlassMod mod;
    return mod;
}
WeatherGlassMod::WeatherGlassMod() : mSelf(*ll::mod::NativeMod::current()) {
    gMod.store(this,std::memory_order_release);
}
bool WeatherGlassMod::load() {
    mSelf.getLogger().info("Loading Weather Glass");
    pl::modmenu::ModuleBuilder builder(std::string(kModuleId),"Weather Glass");
    builder.description("Pixel-art rain, snow, frost, dust and breath effects on all glass blocks and panes.")
        .modId(mSelf.getId()).defaultEnabled(true)
        .onToggle([](std::string_view,bool enabled){if(auto *m=gMod.load())m->setEnabled(enabled);})
        .onConfigChanged([](std::string_view,std::string_view key,std::string_view value){if(auto *m=gMod.load())m->onConfigChanged(key,value);})
        .config("rainAmount","Rain on glass (0 Off / 1 Light / 2 Normal / 3 Heavy)",pl::modmenu::ConfigType::SliderInt,"2","0","3")
        .config("rainDetail","Rain detail (0 Vanilla 16x / 1 Detailed 32x / 2 Very detailed 64x)",pl::modmenu::ConfigType::SliderInt,"0","0","2")
        .config("style","Rain style (0 Drops / 1 Streaks)",pl::modmenu::ConfigType::SliderInt,"0","0","1")
        .config("snowAmount","Snow and frost (0 Off / 1 Light / 2 Normal / 3 Heavy)",pl::modmenu::ConfigType::SliderInt,"2","0","3")
        .config("snowDetail","Snow detail (0 Vanilla 16x / 1 Detailed 32x / 2 Very detailed 64x)",pl::modmenu::ConfigType::SliderInt,"0","0","2")
        .config("frostInside","Frost inside too",pl::modmenu::ConfigType::Toggle,"1")
        .config("breath","Breath on the glass",pl::modmenu::ConfigType::Toggle,"1")
        .config("fogOpacity","Inside window fog opacity",pl::modmenu::ConfigType::SliderInt,"100","0","100")
        .config("fogWhiteness","Inside window fog whiteness",pl::modmenu::ConfigType::SliderInt,"0","0","100")
        .config("dustAmount","Dust storms (0 Off / 1 Light / 2 Normal / 3 Heavy)",pl::modmenu::ConfigType::SliderInt,"2","0","3")
        .config("dustDetail","Dust detail (0 Vanilla 16x / 1 Detailed 32x / 2 Very detailed 64x)",pl::modmenu::ConfigType::SliderInt,"0","0","2")
        .config("weatherMode","Weather (0 Auto / 1 Always rain / 2 Always snow / 3 Always dust)",pl::modmenu::ConfigType::SliderInt,"0","0","3");
    mMenuRegistered=builder.registerModule();
    if(!mMenuRegistered)mSelf.getLogger().warn("Could not register Weather Glass in LeviLauncher mod menu");
    return true;
}
bool WeatherGlassMod::enable(){setEnabled(true);mSelf.getLogger().info("Weather Glass enabled");return true;}
bool WeatherGlassMod::disable(){setEnabled(false);mSelf.getLogger().info("Weather Glass disabled");return true;}
bool WeatherGlassMod::unload(){
    setEnabled(false);
    if(mMenuRegistered){pl::modmenu::unregisterModule(kModuleId);mMenuRegistered=false;}
    gMod.store(nullptr,std::memory_order_release);
    mSelf.getLogger().info("Weather Glass unloaded");
    return true;
}
void WeatherGlassMod::setEnabled(bool enabled) {
    const bool old=mEnabled.exchange(enabled,std::memory_order_acq_rel);
    if(old==enabled&&(!enabled||(gWeatherTickAddress&&gRenderAddress&&gTickAddress)))return;
    if(!enabled){
        removeWeatherHook();removeWorldHooks();
        gLocalPlayer.store(nullptr,std::memory_order_release);
        gLastWetMs.store(0,std::memory_order_release);
        gLastSnowMs.store(0,std::memory_order_release);
        gLastDustMs.store(0,std::memory_order_release);
        gRainLevel.store(0.0f,std::memory_order_release);
        gSnowLevel.store(0.0f,std::memory_order_release);
        gDustLevel.store(0.0f,std::memory_order_release);
        gColdBiomeHint.store(false,std::memory_order_release);
        gDryBiomeHint.store(false,std::memory_order_release);
        gRedSandHint.store(false,std::memory_order_release);
        gHighAltitudeHint.store(false,std::memory_order_release);
        gRainSurface.reset();
        gTopRainSurface.reset();
        gSnowSurface.reset();
        gRainSurfacePixels=0;
        gTopRainSurfacePixels=0;
        gSnowSurfacePixels=0;
        gSurfaceLastUpdateMs=0;
        gSurfaceAccumulatorMs=0;
        gFrostColdValue.store(0.7f,std::memory_order_release);
        gFrostWarmValue.store(0.45f,std::memory_order_release);
        gSnowLedgeValue.store(0.0f,std::memory_order_release);
        gDustFilmValue.store(0.0f,std::memory_order_release);
        gFilmDynamicsInitialized=false;
        gGlassCache.clear();
        gLastGlassScan = {};
        gLastGlassX = gLastGlassY = gLastGlassZ = std::numeric_limits<int>::min();
        gLastGlassRegion = nullptr;
        return;
    }
    if(!installWeatherHook()){
        mSelf.getLogger().warn("Weather signatures not found in libminecraftpe.so");
    }
    if(!installWorldHooks())mSelf.getLogger().warn("World glass rendering signatures not found; glass effects unavailable");
}
bool WeatherGlassMod::installWeatherHook(){
    std::lock_guard lock(mHookMutex);
    if(gWeatherTickAddress&&gOriginalWeatherTick)return true;
    const auto t=pl::memory::resolveSignature(kWeatherTickSignature,kMinecraftLibrary);
    const auto r=pl::memory::resolveSignature(kWeatherGetRainLevelSignature,kMinecraftLibrary);
    const auto l=pl::memory::resolveSignature(kWeatherGetLightningLevelSignature,kMinecraftLibrary);
    if(!t||!r||!l)return false;
    void *original=nullptr;
    if(pl::memory::hook(reinterpret_cast<void *>(t),reinterpret_cast<void *>(&weatherTick),&original)!=0||!original)return false;
    gOriginalWeatherTick=reinterpret_cast<WeatherTickFn>(original);
    gGetRainLevel=reinterpret_cast<WeatherLevelFn>(r);
    gGetLightningLevel=reinterpret_cast<WeatherLevelFn>(l);
    gWeatherTickAddress=t;
    return true;
}
bool WeatherGlassMod::installWorldHooks(){
    std::lock_guard lock(mHookMutex);
    if(gRenderAddress&&gTickAddress)return true;
    const auto tick=pl::memory::resolveSignature(kNormalTickSignature,kMinecraftLibrary);
    const auto render=pl::memory::resolveSignature(kRenderLevelSignature,kMinecraftLibrary);
    const auto begin=pl::memory::resolveSignature(kTessBeginSignature,kMinecraftLibrary);
    const auto color=pl::memory::resolveSignature(kTessColorSignature,kMinecraftLibrary);
    const auto vertexPattern=pl::memory::resolveSignature(kTessVertexSignature,kMinecraftLibrary);
    // BedrockTools' TessellatorVertex signature is anchored 32 bytes into the function.
    const auto vertex=vertexPattern>32?vertexPattern-32:0;
    const auto mesh=pl::memory::resolveSignature(kRenderMeshSignature,kMinecraftLibrary);
    const auto get=pl::memory::resolveSignature(kGetBlockSignature,kMinecraftLibrary);
    const auto solid=pl::memory::resolveSignature(kIsSolidSignature,kMinecraftLibrary);
    if(!tick||!render||!begin||!color||!vertex||!mesh||!get||!solid)return false;
    gTessBegin=reinterpret_cast<TessBeginFn>(begin);
    gTessColor=reinterpret_cast<TessColorFn>(color);
    gTessVertex=reinterpret_cast<TessVertexFn>(vertex);
    gRenderMesh=reinterpret_cast<RenderMeshFn>(mesh);
    gGetBlock=reinterpret_cast<GetBlockFn>(get);
    gIsSolid=reinterpret_cast<IsSolidFn>(solid);
    const auto biome=pl::memory::resolveSignature(kGetBiomeSignature,kMinecraftLibrary);
    const auto temperature=pl::memory::resolveSignature(kBiomeTemperatureSignature,kMinecraftLibrary);
    const auto timePattern=pl::memory::resolveSignature(kGetTimeSignature,kMinecraftLibrary);
    gGetBiome=biome?reinterpret_cast<GetBiomeFn>(biome):nullptr;
    gBiomeTemperature=temperature?reinterpret_cast<BiomeTemperatureFn>(temperature):nullptr;
    const auto timeFn=timePattern>32?timePattern-32:0;
    gGetTime=timeFn?reinterpret_cast<GetTimeFn>(timeFn):nullptr;
    if(!gTickAddress){
        void *original=nullptr;
        if(pl::memory::hook(reinterpret_cast<void *>(tick),reinterpret_cast<void *>(&normalTick),&original)!=0||!original)return false;
        gOriginalTick=reinterpret_cast<TickFn>(original);gTickAddress=tick;
    }
    if(!gRenderAddress){
        void *original=nullptr;
        if(pl::memory::hook(reinterpret_cast<void *>(render),reinterpret_cast<void *>(&renderDetour),&original)!=0||!original){
            if(gTickAddress){pl::memory::unhook(reinterpret_cast<void *>(gTickAddress),reinterpret_cast<void *>(&normalTick));gTickAddress=0;gOriginalTick=nullptr;}
            return false;
        }
        gOriginalRender=reinterpret_cast<RenderFn>(original);gRenderAddress=render;
    }
    return true;
}
void WeatherGlassMod::removeWeatherHook(){
    std::lock_guard lock(mHookMutex);
    if(gWeatherTickAddress)pl::memory::unhook(reinterpret_cast<void *>(gWeatherTickAddress),reinterpret_cast<void *>(&weatherTick));
    gWeatherTickAddress=0;gOriginalWeatherTick=nullptr;gGetRainLevel=nullptr;gGetLightningLevel=nullptr;
    gRainLevel.store(0,std::memory_order_release);gSnowLevel.store(0,std::memory_order_release);gDustLevel.store(0,std::memory_order_release);gLightningLevel.store(0,std::memory_order_release);
}
void WeatherGlassMod::removeWorldHooks(){
    std::lock_guard lock(mHookMutex);
    if(gRenderAddress)pl::memory::unhook(reinterpret_cast<void *>(gRenderAddress),reinterpret_cast<void *>(&renderDetour));
    if(gTickAddress)pl::memory::unhook(reinterpret_cast<void *>(gTickAddress),reinterpret_cast<void *>(&normalTick));
    gRenderAddress=0;gTickAddress=0;gOriginalRender=nullptr;gOriginalTick=nullptr;
    gTessBegin=nullptr;gTessColor=nullptr;gTessVertex=nullptr;gRenderMesh=nullptr;gGetBlock=nullptr;gIsSolid=nullptr;
    gGetBiome=nullptr;gBiomeTemperature=nullptr;gGetTime=nullptr;
}
void WeatherGlassMod::onConfigChanged(std::string_view key,std::string_view value){
    try{
        const auto number=[&](){return std::stoi(std::string(value));};
        const auto toggle=[&](){
            return value=="1" || value=="true" || value=="on" || value=="ON" || value=="True";
        };
        if(key=="rainAmount"||key=="amount"){gDropAmount.store(std::clamp(number(),0,3),std::memory_order_release);return;}
        if(key=="rainDetail"||key=="detail"){gRainDetail.store(std::clamp(number(),0,2),std::memory_order_release);return;}
        if(key=="style"){gDropStyle.store(std::clamp(number(),0,1),std::memory_order_release);return;}
        if(key=="snowAmount"){gSnowAmount.store(std::clamp(number(),0,3),std::memory_order_release);return;}
        if(key=="snowDetail"){gSnowDetail.store(std::clamp(number(),0,2),std::memory_order_release);return;}
        if(key=="dustAmount"){gDustAmount.store(std::clamp(number(),0,3),std::memory_order_release);return;}
        if(key=="dustDetail"){gDustDetail.store(std::clamp(number(),0,2),std::memory_order_release);return;}
        if(key=="weatherMode"){gWeatherMode.store(std::clamp(number(),0,3),std::memory_order_release);return;}
        if(key=="frostInside"){gFrostInside.store(toggle(),std::memory_order_release);return;}
        if(key=="breath"){gBreathEnabled.store(toggle(),std::memory_order_release);return;}
        if(key=="fogOpacity"){gFogOpacity.store(std::clamp(number(),0,100),std::memory_order_release);return;}
        if(key=="fogWhiteness"){gFogWhiteness.store(std::clamp(number(),0,100),std::memory_order_release);return;}
    }catch(...){mSelf.getLogger().warn("Ignored invalid Weather Glass setting: {}",key);}
}
} // namespace weather_glass
