#include "mod/MyMod.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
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
struct GlassBlock { int x, y, z; bool pane; bool paneAlongX; bool paneAlongZ; std::array<bool,4> exterior{}; };
struct Segment { Vec3 a, b; uint32_t color; float width; int planeAxis; int normalSign; };
struct PixelQuad { Vec3 a, b, c, d; uint32_t color; };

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
    const bool cold = gColdBiomeHint.load(std::memory_order_acquire) ||
                      gHighAltitudeHint.load(std::memory_order_acquire);
    const bool dry = gDryBiomeHint.load(std::memory_order_acquire);
    const float precipitation = std::clamp(rain, 0.0f, 1.0f);
    const float storm = std::clamp(lightning, 0.0f, 1.0f);
    const int mode = std::clamp(gWeatherMode.load(std::memory_order_acquire),0,3);
    const float autoRain=(cold||dry)?0.0f:precipitation;
    const float autoSnow=cold?precipitation:0.0f;
    const float autoDust=(dry&&storm>0.15f)?std::max(storm,precipitation*0.35f):0.0f;
    const float rainOut=mode==1?1.0f:(mode==0?autoRain:0.0f);
    const float snowOut=mode==2?1.0f:(mode==0?autoSnow:0.0f);
    const float dustOut=mode==3?1.0f:(mode==0?autoDust:0.0f);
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
bool deepRoof(void *region, const BlockPos &p) {
    if (!gIsSolid) return false;
    for (int d = 1; d <= 3; ++d) {
        const BlockPos above{p.x, p.y + d, p.z};
        if (d == 3 && gIsSolid(region, &above)) return true;
    }
    return false;
}
bool faceGetsWeather(void *region,const GlassBlock &b,int face) {
    if(!valid(region)||!gGetBlock||!gIsSolid) return false;
    int nx=0,nz=0;
    switch(face) {
        case 0: nz=-1; break;
        case 1: nz= 1; break;
        case 2: nx=-1; break;
        default:nx= 1; break;
    }
    const BlockPos outside{b.x+nx,b.y,b.z+nz};
    const void *outsideBlock=gGetBlock(region,&outside,0);
    // A neighboring pane or solid block closes this surface. Weather is
    // only drawn on an actually exterior-facing glass face.
    if(isGlass(outsideBlock)||gIsSolid(region,&outside)) return false;

    // A ceiling several blocks above this side means the face is inside
    // a room, not on the exterior of the house.
    for(int height=1;height<=8;++height) {
        const BlockPos overhead{outside.x,outside.y+height,outside.z};
        if(gIsSolid(region,&overhead)) {
            if(height>=3) return false;
            break; // one- or two-block short canopy can still receive slanted rain
        }
    }

    // A one- or two-block overhang still admits slanted rain. Three or more
    // consecutive roof blocks extending out from the window form a deep porch.
    int coveredDepth=0;
    for(int depth=1;depth<=4;++depth) {
        const BlockPos roof{outside.x+nx*depth,b.y+1,outside.z+nz*depth};
        if(gIsSolid(region,&roof)) ++coveredDepth;
        else break;
    }
    return coveredDepth<3;
}
void scanGlass(void *region, int cx, int cy, int cz, std::vector<GlassBlock> &out) {
    out.clear();
    if (!valid(region) || !gGetBlock) return;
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
                for(int face=0;face<4;++face) {
                    if(pane && ((face<2&&!alongX)||(face>=2&&!alongZ))) continue;
                    entry.exterior[face]=faceGetsWeather(region,entry,face);
                }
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
void segment(std::vector<Segment> &v, Vec3 a, Vec3 b, uint32_t c, float width, int planeAxis, int normalSign) { v.push_back({a,b,c,width,planeAxis,normalSign}); }

void makeDrops(const GlassBlock &b, int face, float strength, float t, int amount, int style,
               std::vector<Segment> &tails, std::vector<Segment> &shine) {
    const uint32_t seed0 = hash32(static_cast<uint32_t>(b.x)*73428767U ^
        static_cast<uint32_t>(b.y)*912931U ^ static_cast<uint32_t>(b.z)*19349663U ^
        static_cast<uint32_t>(face)*83492791U);
    const uint32_t ca = static_cast<uint32_t>(std::clamp(88.0f*strength,0.0f,125.0f));
    const uint32_t sa = static_cast<uint32_t>(std::clamp(175.0f*strength,0.0f,235.0f));
    const uint32_t tailColor=(ca<<24)|0x0085B9D8;
    const uint32_t beadColor=(static_cast<uint32_t>(std::clamp(142.0f*strength,0.0f,205.0f))<<24)|0x00A8D7EC;
    const uint32_t shineColor=(sa<<24)|0x00E4F8FF;
    const int planeAxis=face<2?0:1;
    const int normalSign=(face==0||face==2)?-1:1;
    const auto point=[&](float u,float v)->Vec3 {
        const float x=static_cast<float>(b.x), y=static_cast<float>(b.y), z=static_cast<float>(b.z);
        constexpr float inset=0.07f, off=0.006f;
        switch(face) {
            case 0: return {x+inset+u*0.86f,y+inset+v*0.86f,z-off};
            case 1: return {x+inset+u*0.86f,y+inset+v*0.86f,z+1.0f+off};
            case 2: return {x-off,y+inset+v*0.86f,z+inset+u*0.86f};
            default:return {x+1.0f+off,y+inset+v*0.86f,z+inset+u*0.86f};
        }
    };
    for(int i=0;i<amount;++i) {
        const uint32_t seed=seed0+static_cast<uint32_t>(i*0x9e3779b9U);
        const float u=0.10f+random01(seed)*0.80f;
        const float speed=0.13f+random01(seed^0x02e5be93U)*0.22f;
        const float cycle=std::fmod(random01(seed^0x68bc21ebU)+t*speed,1.0f);
        // Quantized travel gives larger drops the characteristic stop-start movement.
        const float step=std::floor(cycle*9.0f)/9.0f;
        const float v=0.08f+(1.0f-step)*0.82f;
        const float radius=0.012f+random01(seed^0x967a889bU)*0.022f;
        const float length=style==1?0.34f:radius*(3.0f+random01(seed^0x4cf5ad43U)*2.5f);
        const Vec3 head=point(u,v);
        const Vec3 tail=point(u,std::max(0.02f,v-length));
        segment(tails,tail,head,tailColor,0.0045f,planeAxis,normalSign);
        if(style==0) {
            // Overlapping horizontal ribbons form a soft, filled bead instead of a hairline.
            for(int band=0;band<5;++band) {
                const float q=(static_cast<float>(band)-2.0f)/2.4f;
                const float half=radius*std::sqrt(std::max(0.0f,1.0f-q*q));
                const float yy=v+q*radius*1.25f;
                segment(tails,point(u-half,yy),point(u+half,yy),
                        beadColor,0.006f,planeAxis,normalSign);
            }
            segment(shine,point(u-radius*0.50f,v+radius*0.30f),
                    point(u-radius*0.08f,v+radius*0.72f),
                    shineColor,0.0035f,planeAxis,normalSign);
        } else {
            segment(shine,point(u+0.009f,std::max(0.02f,v-length*0.65f)),
                    point(u+0.009f,v),shineColor,0.004f,planeAxis,normalSign);
        }
    }
}

void makeSnow(const GlassBlock &b, int face, float strength, float t, int amount,
              std::vector<Segment> &flakes, std::vector<Segment> &frost) {
    const uint32_t seed0=hash32(static_cast<uint32_t>(b.x)*73428767U ^
        static_cast<uint32_t>(b.y)*912931U ^ static_cast<uint32_t>(b.z)*19349663U ^
        static_cast<uint32_t>(face)*83492791U ^ 0xA511E9B3U);
    const uint32_t flakeAlpha=static_cast<uint32_t>(std::clamp(210.0f*strength,0.0f,235.0f));
    const uint32_t frostAlpha=static_cast<uint32_t>(std::clamp(155.0f*strength,0.0f,190.0f));
    const uint32_t flakeColor=(flakeAlpha<<24)|0x00F1FAFF;
    const uint32_t frostColor=(frostAlpha<<24)|0x00CDEBFA;
    const int planeAxis=face<2?0:1;
    const int normalSign=(face==0||face==2)?-1:1;
    const auto point=[&](float u,float v)->Vec3 {
        const float x=static_cast<float>(b.x), y=static_cast<float>(b.y), z=static_cast<float>(b.z);
        constexpr float inset=0.035f, off=0.008f;
        switch(face) {
            case 0: return {x+inset+u*0.93f,y+inset+v*0.93f,z-off};
            case 1: return {x+inset+u*0.93f,y+inset+v*0.93f,z+1.0f+off};
            case 2: return {x-off,y+inset+v*0.93f,z+inset+u*0.93f};
            default:return {x+1.0f+off,y+inset+v*0.93f,z+inset+u*0.93f};
        }
    };

    const int count=std::max(2,amount*2);
    for(int i=0;i<count;++i) {
        const uint32_t seed=seed0+static_cast<uint32_t>(i*0x9e3779b9U);
        const float u=0.08f+random01(seed)*0.84f;
        const float drift=std::fmod(random01(seed^0x68bc21ebU)+t*0.035f,1.0f);
        const float v=0.08f+drift*0.84f;
        const float size=0.010f+random01(seed^0x967a889bU)*0.018f;
        const Vec3 c=point(u,v);
        // Tiny six-armed flakes catch the light and stay attached to the pane.
        segment(flakes,point(u-size,v),point(u+size,v),flakeColor,0.0028f,planeAxis,normalSign);
        segment(flakes,point(u,v-size),point(u,v+size),flakeColor,0.0028f,planeAxis,normalSign);
        segment(flakes,point(u-size*0.68f,v-size*0.68f),
                point(u+size*0.68f,v+size*0.68f),flakeColor,0.0022f,planeAxis,normalSign);
        segment(flakes,point(u-size*0.68f,v+size*0.68f),
                point(u+size*0.68f,v-size*0.68f),flakeColor,0.0022f,planeAxis,normalSign);
        (void)c;
    }

    // Frost creeps inward from the four edges, with denser branching in the corners.
    const float growth=std::clamp(strength,0.0f,1.0f);
    const int branches=2+static_cast<int>(growth*5.0f);
    for(int edge=0;edge<4;++edge) {
        for(int i=0;i<branches;++i) {
            const float along=(static_cast<float>(i)+0.5f)/static_cast<float>(branches);
            const float depth=0.035f+growth*(0.08f+random01(seed0^static_cast<uint32_t>(i*31+edge))*0.10f);
            float u=along, v=0.0f;
            if(edge==0){v=0.02f;u=along;}
            if(edge==1){v=0.98f;u=along;}
            if(edge==2){u=0.02f;v=along;}
            if(edge==3){u=0.98f;v=along;}
            const float du=(edge<2?0.015f:depth);
            const float dv=(edge<2?depth:0.015f);
            const Vec3 root=point(u,v);
            const Vec3 tip=point(std::clamp(u+(edge==2?du:(edge==3?-du:0.0f)),0.01f,0.99f),
                                 std::clamp(v+(edge==0?dv:(edge==1?-dv:0.0f)),0.01f,0.99f));
            segment(frost,root,tip,frostColor,0.0025f,planeAxis,normalSign);
            const float fork=depth*0.45f;
            segment(frost,tip,point(std::clamp(u+fork,0.01f,0.99f),
                                     std::clamp(v+(edge==0?depth*0.55f:(edge==1?-depth*0.55f:fork)),0.01f,0.99f)),frostColor,0.002f,planeAxis,normalSign);
            segment(frost,tip,point(std::clamp(u-fork,0.01f,0.99f),
                                     std::clamp(v+(edge==0?depth*0.55f:(edge==1?-depth*0.55f:-fork)),0.01f,0.99f)),frostColor,0.002f,planeAxis,normalSign);
        }
    }

    // A fine, irregular white lip along the bottom edge suggests settled snow.
    for(int i=0;i<5;++i) {
        const float u0=0.08f+static_cast<float>(i)*0.17f;
        const float u1=u0+0.13f;
        const float lift=0.018f+random01(seed0^static_cast<uint32_t>(i*97))*0.035f;
        segment(frost,point(u0,0.035f+lift),point(u1,0.035f+lift),frostColor,0.004f,planeAxis,normalSign);
    }
}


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
void putScaled(PixelCanvas &canvas,int size,int x,int y,int scale,uint32_t color) {
    for(int yy=0;yy<scale;++yy)
        for(int xx=0;xx<scale;++xx)
            putPixel(canvas,size,x*scale+xx,y*scale+yy,color);
}
void drawPixelDisc(PixelCanvas &canvas,int size,int cx,int cy,int radius,uint32_t color) {
    radius=std::max(0,radius);
    for(int y=-radius;y<=radius;++y)
        for(int x=-radius;x<=radius;++x)
            if(x*x+y*y<=radius*radius+radius)
                putPixel(canvas,size,cx+x,cy+y,color);
}
void drawPixelLine(PixelCanvas &canvas,int size,int x0,int y0,int x1,int y1,
                   int width,uint32_t color) {
    int dx=std::abs(x1-x0), sx=x0<x1?1:-1;
    int dy=-std::abs(y1-y0), sy=y0<y1?1:-1;
    int err=dx+dy;
    for(;;) {
        drawPixelDisc(canvas,size,x0,y0,std::max(0,width/2),color);
        if(x0==x1&&y0==y1) break;
        const int e2=2*err;
        if(e2>=dy){err+=dy;x0+=sx;}
        if(e2<=dx){err+=dx;y0+=sy;}
    }
}
void drawRainPixels(PixelCanvas &canvas,int maxSize,const GlassBlock &b,int face,
                    float strength,float elapsed,int amount,int style,int detail) {
    if(amount<=0||strength<0.015f) return;
    const int sourceSize=16<<std::clamp(detail,0,2);
    const int scale=std::max(1,maxSize/sourceSize);
    const int tileU=(face<2)?b.x:b.z;
    const int tileV=b.y;
    const int count=amount*2+1;
    std::vector<RainDropPixel> drops;
    drops.reserve(128);

    // Every window block samples the same world-seeded drops in neighboring
    // blocks. That makes a droplet continue across block seams instead of
    // restarting at each glass block.
    for(int su=tileU-1;su<=tileU+1;++su) {
        for(int sv=tileV;sv<=tileV+2;++sv) {
            const uint32_t tileSeed=hash32(static_cast<uint32_t>(su)*73428767U ^
                static_cast<uint32_t>(sv)*912931U ^
                static_cast<uint32_t>((face<2?b.z:b.x))*19349663U ^
                static_cast<uint32_t>(face)*83492791U);
            for(int i=0;i<count;++i) {
                const uint32_t seed=tileSeed+static_cast<uint32_t>(i*0x9e3779b9U);
                const float sizeRand=random01(seed^0x6d2b79f5U);
                const float speed=0.026f+random01(seed^0x02e5be93U)*0.025f;
                const float cycle=std::fmod(random01(seed^0x68bc21ebU)+elapsed*speed,1.0f);
                // The water advances in small pixel steps, pausing between
                // movements so larger beads run down in visible little jerks.
                const float travel=std::floor(cycle*14.0f)/14.0f*1.08f;
                const float worldV=static_cast<float>(sv)+0.18f+
                    random01(seed^0x967a889bU)*0.72f-travel;
                const float sway=std::sin(elapsed*0.18f+
                    random01(seed^0x4cf5ad43U)*6.28318f)*0.012f;
                const float worldU=static_cast<float>(su)+0.08f+
                    random01(seed^0x1234abcdU)*0.84f+sway;
                const float localU=worldU-static_cast<float>(tileU);
                const float localV=worldV-static_cast<float>(tileV);
                if(localU<-0.12f||localU>1.12f||localV<-0.15f||localV>1.15f) continue;

                // At Vanilla 16x most beads are one or two pixels wide;
                // higher presets scale the same source-space shape cleanly.
                const float radius=(0.72f+sizeRand*0.78f)*
                                   (static_cast<float>(sourceSize)/16.0f);
                const float trail=style==1
                    ? static_cast<float>(sourceSize)*(0.18f+random01(seed^0x8da6b343U)*0.16f)
                    : radius*(2.8f+random01(seed^0x51ed270bU)*4.0f);
                drops.push_back({localU*sourceSize*scale,
                    (1.0f-localV)*sourceSize*scale,radius*scale,trail*scale,true});
            }
        }
    }

    // Nearby beads collect one another. The combined bead becomes wider and
    // heavier and carries the merged trail with it.
    for(size_t i=0;i<drops.size();++i) {
        if(!drops[i].alive) continue;
        for(size_t j=i+1;j<drops.size();++j) {
            if(!drops[j].alive) continue;
            const float dx=drops[i].x-drops[j].x;
            const float dy=drops[i].y-drops[j].y;
            const float limit=(drops[i].radius+drops[j].radius)*0.88f;
            if(dx*dx+dy*dy<limit*limit) {
                drops[i].radius=std::min(static_cast<float>(maxSize)*0.060f,
                    std::sqrt(drops[i].radius*drops[i].radius+
                              drops[j].radius*drops[j].radius));
                drops[i].trail=std::max(drops[i].trail,drops[j].trail)+
                               drops[j].radius*0.55f;
                drops[j].alive=false;
            }
        }
    }

    const uint32_t tail=rgba(127,174,199,static_cast<int>(std::clamp(92.0f*strength,0.0f,125.0f)));
    const uint32_t body=rgba(172,207,222,static_cast<int>(155.0f*strength));
    const uint32_t edge=rgba(218,237,246,static_cast<int>(190.0f*strength));
    const uint32_t shine=rgba(250,253,255,static_cast<int>(225.0f*strength));

    for(const auto &d:drops) {
        if(!d.alive) continue;
        const int x=static_cast<int>(std::lround(d.x));
        const int y=static_cast<int>(std::lround(d.y));
        const int rx=std::max(1,static_cast<int>(std::lround(d.radius*0.82f)));
        const int ry=std::max(1,static_cast<int>(std::lround(d.radius*1.18f)));
        const int tailLen=std::max(1,static_cast<int>(std::lround(d.trail)));
        const int trailWidth=style==1?std::max(1,scale):std::max(1,rx*2-1);
        drawPixelLine(canvas,maxSize,x,y-tailLen,x,y,trailWidth,tail);

        if(style==0) {
            // A slightly elongated, asymmetrical pixel bead with a bright
            // upper highlight is closer to a water meniscus than a dot.
            for(int py=-ry;py<=ry;++py) {
                for(int px=-rx;px<=rx;++px) {
                    const float nx=static_cast<float>(px)/static_cast<float>(rx+1);
                    const float ny=static_cast<float>(py)/static_cast<float>(ry+1);
                    const float dist=nx*nx+ny*ny;
                    const float edgeLimit=(py>0)?1.08f:0.92f;
                    if(dist<=edgeLimit) putPixel(canvas,maxSize,x+px,y+py,body);
                    if(dist<=0.72f) putPixel(canvas,maxSize,x+px,y+py,edge);
                }
            }
            putPixel(canvas,maxSize,x-std::max(1,rx/2),y-std::max(1,ry/2),shine);
            if(rx>=2) putPixel(canvas,maxSize,x-1,y,edge);
        } else {
            // Streaks are fine trickles with a small weighted bead at the end.
            drawPixelDisc(canvas,maxSize,x,y,std::max(1,scale),edge);
            putPixel(canvas,maxSize,x-1,y-1,shine);
        }
    }
}
void drawSnowPixels(PixelCanvas &canvas,int maxSize,const GlassBlock &b,int face,
                    float snow,float frost,int amount,int detail,bool outsideFace,
                    bool snowActive,int64_t snowStoppedAt,int64_t now,bool night) {
    const int sourceSize=16<<std::clamp(detail,0,2);
    const int scale=std::max(1,maxSize/sourceSize);
    const float frostGrowth=std::clamp(frost,0.0f,1.0f);
    const uint32_t frostColor=rgba(207,231,242,static_cast<int>(165.0f*frostGrowth));
    const uint32_t frostBright=rgba(235,246,251,static_cast<int>(190.0f*frostGrowth));
    const uint32_t flakeColor=rgba(244,250,255,static_cast<int>(220.0f*std::clamp(snow,0.0f,1.0f)));
    const uint32_t snowColor=rgba(238,247,251,static_cast<int>(225.0f*std::clamp(snow,0.0f,1.0f)));

    // Frost is a fixed pixel texture anchored to the window edges. Its
    // shape changes only as the climate-driven frost amount grows or thaws.
    if(frostGrowth>0.025f) {
        const int thickness=std::max(1,static_cast<int>(sourceSize*(0.012f+frostGrowth*0.105f)));
        for(int x=0;x<sourceSize;++x) {
            const float corner=std::max(std::abs((x/(float)sourceSize)-0.5f)*2.0f,0.0f);
            const int extra=static_cast<int>(corner*frostGrowth*sourceSize*0.055f);
            const uint32_t seed=hash32(static_cast<uint32_t>(b.x*91+b.y*17+b.z*53+x*13+face*7));
            const int jitter=static_cast<int>(random01(seed)*3.0f);
            for(int k=0;k<thickness+extra;++k) {
                const int inset=k+jitter;
                putScaled(canvas,maxSize,x,inset,scale,k%3==0?frostBright:frostColor);
                putScaled(canvas,maxSize,x,sourceSize-1-inset,scale,k%3==0?frostBright:frostColor);
            }
        }
        for(int y=0;y<sourceSize;++y) {
            const float corner=std::max(std::abs((y/(float)sourceSize)-0.5f)*2.0f,0.0f);
            const int extra=static_cast<int>(corner*frostGrowth*sourceSize*0.055f);
            for(int k=0;k<thickness+extra;++k) {
                putScaled(canvas,maxSize,k,y,scale,frostColor);
                putScaled(canvas,maxSize,sourceSize-1-k,y,scale,frostColor);
            }
        }
        const int branches=std::max(2,static_cast<int>(frostGrowth*sourceSize/5.0f));
        for(int i=0;i<branches;++i) {
            const uint32_t seed=hash32(static_cast<uint32_t>(b.x*193+b.y*37+b.z*71+i*29+face*101));
            const int x=1+static_cast<int>(random01(seed)*(sourceSize-2));
            const int depth=2+static_cast<int>(random01(seed^0x8da6b343U)*thickness*2.5f);
            for(int k=0;k<depth;++k) {
                putScaled(canvas,maxSize,x+k/3,k,scale,frostBright);
                putScaled(canvas,maxSize,sourceSize-1-x-k/3,sourceSize-1-k,scale,frostBright);
            }
        }
    }

    // Snowflakes are attached to the outside of the glass. Their pixel
    // coordinates are deterministic and NEVER use frame time, so they do
    // not drift, orbit or slide. After snowfall stops, individual flakes
    // fade in a staggered order.
    if(outsideFace && snow>0.015f && amount>0) {
        const int flakeCount=amount*3;
        for(int i=0;i<flakeCount;++i) {
            const uint32_t seed=hash32(static_cast<uint32_t>(
                b.x*73428767U ^ b.y*912931U ^ b.z*19349663U ^
                face*83492791U ^ i*0x9e3779b9U));
            float fade=1.0f;
            if(!snowActive && snowStoppedAt>0) {
                const int64_t stagger=static_cast<int64_t>(random01(seed^0x967a889bU)*9000.0f);
                const int64_t age=now-snowStoppedAt-stagger;
                fade=age<=0?1.0f:std::clamp(1.0f-static_cast<float>(age)/12000.0f,0.0f,1.0f);
            }
            if(fade<=0.01f) continue;
            const int px=1+static_cast<int>(random01(seed)*(sourceSize-2));
            const int py=1+static_cast<int>(random01(seed^0x68bc21ebU)*(sourceSize-2));
            const uint32_t flake=rgba(246,251,255,
                static_cast<int>(220.0f*fade*(0.45f+random01(seed^0x4cf5ad43U)*0.55f)));
            putScaled(canvas,maxSize,px,py,scale,flake);
            if(sourceSize>=32) {
                if(random01(seed^0x8da6b343U)>0.45f) putScaled(canvas,maxSize,px-1,py,scale,flakeColor);
                putScaled(canvas,maxSize,px+1,py,scale,flakeColor);
                putScaled(canvas,maxSize,px,py-1,scale,flakeColor);
                if(random01(seed^0x51ed270bU)>0.45f) putScaled(canvas,maxSize,px,py+1,scale,flakeColor);
            }
        }

        // Snow remains settled along the outside bottom edge and heaps up
        // toward the corners; it does not travel across the pane.
        const int pile=std::max(1,static_cast<int>(sourceSize*snow*0.15f));
        for(int x=0;x<sourceSize;++x) {
            const float edge=std::abs((x/(float)std::max(1,sourceSize-1))-0.5f)*2.0f;
            const float heap=0.55f+edge*0.7f;
            const int h=static_cast<int>(pile*heap);
            for(int k=0;k<h;++k)
                putScaled(canvas,maxSize,x,sourceSize-1-k,scale,(k%3==0)?frostBright:snowColor);
        }
    }
    (void)snowActive;
    (void)night;
}
void drawDustPixels(PixelCanvas &canvas,int maxSize,int detail,float dust,int amount,bool red,
                    const GlassBlock &b,int face) {
    if(dust<0.015f||amount<=0) return;
    const int sourceSize=16<<std::clamp(detail,0,2);
    const int scale=std::max(1,maxSize/sourceSize);
    const uint32_t sand=red?rgba(180,91,61,static_cast<int>(180*dust)):rgba(191,158,104,static_cast<int>(180*dust));
    const uint32_t light=red?rgba(218,132,92,static_cast<int>(150*dust)):rgba(225,199,151,static_cast<int>(150*dust));
    const int frame=std::max(1,static_cast<int>(sourceSize*(0.012f+dust*0.045f)));
    for(int i=0;i<sourceSize;++i) {
        for(int k=0;k<frame;++k) {
            putScaled(canvas,maxSize,i,k,scale,(i%4==0)?light:sand);
            putScaled(canvas,maxSize,i,sourceSize-1-k,scale,(i%3==0)?light:sand);
            putScaled(canvas,maxSize,k,i,scale,sand);
            putScaled(canvas,maxSize,sourceSize-1-k,i,scale,sand);
        }
    }
    const int grains=amount*sourceSize/3;
    for(int i=0;i<grains;++i) {
        const uint32_t seed=hash32(static_cast<uint32_t>(b.x*193+b.y*37+b.z*71+i*29+face*101));
        const int x=1+static_cast<int>(random01(seed)*(sourceSize-2));
        const int y=frame+static_cast<int>(random01(seed^0x8da6b343U)*(sourceSize-frame*2));
        putScaled(canvas,maxSize,x,y,scale,(i%4==0)?light:sand);
    }
    const int pile=std::max(1,static_cast<int>(sourceSize*dust*0.10f));
    for(int x=0;x<sourceSize;++x) {
        const float corner=std::abs((x/(float)std::max(1,sourceSize-1))-0.5f)*2.0f;
        const int h=static_cast<int>(pile*(0.45f+corner*0.85f));
        for(int k=0;k<h;++k) putScaled(canvas,maxSize,x,sourceSize-1-k,scale,(k%3==0)?light:sand);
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
            out.push_back({a,p,c,d,color});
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
void drawSegments(void *ctx,void *tess,void *mat,const std::vector<Segment>&v,
                  float cx,float cy,float cz) {
    if(v.empty()) return;
    // QuadList draws filled ribbons, so droplets have visible body instead of hairline strokes.
    gTessBegin(tess,nullptr,1,static_cast<int>(v.size()*4),0);
    for(const auto &s:v) {
        const auto c=s.color;
        gTessColor(tess,((c>>16)&255)/255.f,((c>>8)&255)/255.f,(c&255)/255.f,((c>>24)&255)/255.f);
        const float dx=s.b.x-s.a.x,dy=s.b.y-s.a.y,dz=s.b.z-s.a.z;
        const float len=std::max(0.00001f,std::sqrt(dx*dx+dy*dy+dz*dz));
        Vec3 side{};
        if(s.planeAxis==0) side={-dy/len*s.width*s.normalSign,dx/len*s.width*s.normalSign,0.0f};
        else side={0.0f,-dz/len*s.width*s.normalSign,dy/len*s.width*s.normalSign};
        gTessVertex(tess,s.a.x+side.x-cx,s.a.y+side.y-cy,s.a.z+side.z-cz);
        gTessVertex(tess,s.a.x-side.x-cx,s.a.y-side.y-cy,s.a.z-side.z-cz);
        gTessVertex(tess,s.b.x-side.x-cx,s.b.y-side.y-cy,s.b.z-side.z-cz);
        gTessVertex(tess,s.b.x+side.x-cx,s.b.y+side.y-cy,s.b.z+side.z-cz);
    }
    alignas(8) char meshData[0x58]{};
    gRenderMesh(ctx,tess,mat,meshData);
}
void drawGlass(void *renderer,void *ctx) {
    auto *mod=gMod.load(std::memory_order_acquire);
    if(!mod || !mod->isEnabled() || !valid(renderer) || !valid(ctx) ||
       !valid(gLocalPlayer.load(std::memory_order_acquire)) ||
       !gTessBegin || !gTessColor || !gTessVertex || !gRenderMesh || !gGetBlock) return;

    const int64_t now=clockMs();
    const int64_t wet=gLastWetMs.load(std::memory_order_acquire);
    const int64_t snowWet=gLastSnowMs.load(std::memory_order_acquire);
    const int64_t dustWet=gLastDustMs.load(std::memory_order_acquire);
    const float wetFade=wet>0?std::clamp(1.0f-static_cast<float>(now-wet)/30000.0f,0.0f,1.0f):0.0f;
    const float snowFade=snowWet>0?std::clamp(1.0f-static_cast<float>(now-snowWet)/60000.0f,0.0f,1.0f):0.0f;
    const float dustFade=dustWet>0?std::clamp(1.0f-static_cast<float>(now-dustWet)/180000.0f,0.0f,1.0f):0.0f;
    const float rainStrength=std::max(gRainLevel.load(std::memory_order_acquire),wetFade*0.58f);
    const float snowStrength=std::max(gSnowLevel.load(std::memory_order_acquire),snowFade*0.68f);
    const float dustStrength=std::max(gDustLevel.load(std::memory_order_acquire),dustFade*0.78f);
    const bool cold=gColdBiomeHint.load(std::memory_order_acquire) ||
                    gHighAltitudeHint.load(std::memory_order_acquire);
    const float frostStrength=cold?std::clamp(0.28f+snowStrength*0.62f,0.0f,1.0f):snowStrength*0.65f;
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

    void *rendererPlayer=field<void *>(renderer,0x440);
    if(!valid(rendererPlayer)) return;
    const Vec3 camera=field<Vec3>(rendererPlayer,0x61C);
    if(!std::isfinite(camera.x)||!std::isfinite(camera.y)||!std::isfinite(camera.z)) return;
    void *tess=field<void *>(ctx,0xB0);
    if(!valid(tess)) return;
    auto *material=reinterpret_cast<std::byte *>(rendererPlayer)+0x1090;
    if(!valid(field<void *>(material,0))) return;

    static std::vector<GlassBlock> glass;
    static auto lastScan=std::chrono::steady_clock::time_point{};
    static int lastX=std::numeric_limits<int>::min(),lastY=lastX,lastZ=lastX;
    static void *lastRegion=nullptr;
    const int x=static_cast<int>(std::floor(pos.x)),y=static_cast<int>(std::floor(pos.y)),z=static_cast<int>(std::floor(pos.z));
    const auto scanTime=std::chrono::steady_clock::now();
    const bool moved=std::abs(static_cast<long long>(x)-lastX)>=3||
                    std::abs(static_cast<long long>(y)-lastY)>=3||
                    std::abs(static_cast<long long>(z)-lastZ)>=3;
    const bool firstScan=lastScan.time_since_epoch().count()==0;
    if(firstScan||moved||region!=lastRegion||scanTime-lastScan>std::chrono::milliseconds(120)) {
        scanGlass(region,x,y,z,glass);
        lastX=x;lastY=y;lastZ=z;lastRegion=region;lastScan=scanTime;
    }
    if(glass.empty()) return;

    int worldTime=0;
    void *level=field<void *>(player,0x1F0);
    if(gGetTime&&valid(level)) worldTime=((gGetTime(level)%24000)+24000)%24000;
    const bool night=worldTime>=13000&&worldTime<=23000;
    const float nightBoost=night?0.22f:0.0f;
    const bool redSand=gRedSandHint.load(std::memory_order_acquire);

    int maxDetail=-1;
    if(rainStrength>0.02f&&rainAmount>0) maxDetail=std::max(maxDetail,rainDetail);
    if((snowStrength>0.02f||frostStrength>0.02f)&&snowAmount>0) maxDetail=std::max(maxDetail,snowDetail);
    if(dustStrength>0.02f&&dustAmount>0) maxDetail=std::max(maxDetail,dustDetail);
    if(cold&&gBreathEnabled.load(std::memory_order_acquire)) maxDetail=std::max(maxDetail,snowDetail);
    if(maxDetail<0) return;
    const int canvasSize=16<<maxDetail;
    std::vector<PixelQuad> quads;
    quads.reserve(std::min<size_t>(glass.size()*100,12000));
    struct BreathMark { float u; float v; int64_t seen; };
    static std::unordered_map<uint64_t,BreathMark> breathMarks;

    const bool snowActive=gSnowLevel.load(std::memory_order_acquire)>0.02f;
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

            PixelCanvas canvas(static_cast<size_t>(canvasSize)*canvasSize,0);
            if(outsideFace&&rainAmount>0&&rainStrength>0.02f)
                drawRainPixels(canvas,canvasSize,b,face,rainStrength,
                               static_cast<float>(now)/1000.0f,rainAmount,style,rainDetail);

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

            const float faceFrost=(outsideFace||insideWindowFace)?frostStrength:0.0f;
            if(snowAmount>0&&(snowStrength>0.02f||faceFrost>0.02f))
                drawSnowPixels(canvas,canvasSize,b,face,
                    outsideFace?snowStrength:0.0f,faceFrost+nightBoost,
                    snowAmount,snowDetail,outsideFace,snowActive,snowWet,now,night);

            if(outsideFace&&dustAmount>0&&dustStrength>0.02f)
                drawDustPixels(canvas,canvasSize,dustDetail,dustStrength,
                               dustAmount,redSand,b,face);

            // Breath only fogs the room-facing side of an exterior window.
            if(insideWindowFace&&cold&&gBreathEnabled.load(std::memory_order_acquire)&&
               cameraOnFace&&planeDistance<1.10f&&localU>=-0.10f&&localU<=1.10f&&
               localV>=-0.10f&&localV<=1.10f) {
                const uint64_t key=(static_cast<uint64_t>(static_cast<uint32_t>(b.x))<<32) ^
                    (static_cast<uint64_t>(static_cast<uint32_t>(b.y))*0x9e3779b97f4a7c15ULL) ^
                    (static_cast<uint64_t>(static_cast<uint32_t>(b.z))*0xbf58476d1ce4e5b9ULL) ^
                    static_cast<uint64_t>(face);
                breathMarks[key]={std::clamp(localU,0.0f,1.0f),std::clamp(localV,0.0f,1.0f),now};
            }
            if(insideWindowFace&&cold&&gBreathEnabled.load(std::memory_order_acquire)) {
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
    }catch(...){mSelf.getLogger().warn("Ignored invalid Weather Glass setting: {}",key);}
}
} // namespace weather_glass
