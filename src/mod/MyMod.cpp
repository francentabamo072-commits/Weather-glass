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

struct Vec3 { float x, y, z; };
struct BlockPos { int32_t x, y, z; };
struct GlassBlock { int x, y, z; };
struct Segment { Vec3 a, b; uint32_t color; };

std::atomic<WeatherGlassMod *> gMod{nullptr};
std::atomic<void *> gLocalPlayer{nullptr};
std::atomic<float> gRainLevel{0.0f};
std::atomic<float> gLightningLevel{0.0f};
std::atomic<int> gDropAmount{3};
std::atomic<int> gDropStyle{0};
std::atomic<int64_t> gLastWetMs{0};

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
    gRainLevel.store(std::clamp(rain, 0.0f, 1.0f), std::memory_order_release);
    gLightningLevel.store(std::clamp(lightning, 0.0f, 1.0f), std::memory_order_release);
    if (rain > 0.2f) gLastWetMs.store(clockMs(), std::memory_order_release);
    mod->onWeatherSample(rain, lightning);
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
    if (n.empty() || !n.starts_with("minecraft:") || n.ends_with("glass_pane")) return false;
    return n == "minecraft:glass" || n == "minecraft:tinted_glass" ||
           n == "minecraft:hard_glass" || n == "minecraft:stained_glass" ||
           n == "minecraft:hard_stained_glass" || n.ends_with("_stained_glass");
}
bool deepRoof(void *region, const BlockPos &p) {
    if (!gIsSolid) return false;
    for (int d = 1; d <= 3; ++d) {
        const BlockPos above{p.x, p.y + d, p.z};
        if (d == 3 && gIsSolid(region, &above)) return true;
    }
    return false;
}
void scanGlass(void *region, int cx, int cy, int cz, std::vector<GlassBlock> &out) {
    out.clear();
    if (!valid(region) || !gGetBlock) return;
    constexpr int r = 9, yr = 4;
    out.reserve(128);
    for (int y = cy - yr; y <= cy + yr; ++y)
        for (int z = cz - r; z <= cz + r; ++z)
            for (int x = cx - r; x <= cx + r; ++x) {
                const BlockPos p{x, y, z};
                const void *b = gGetBlock(region, &p, 0);
                if (isGlass(b) && !deepRoof(region, p)) out.push_back({x, y, z});
            }
    std::sort(out.begin(), out.end(), [=](const GlassBlock &a, const GlassBlock &b) {
        auto d2 = [=](const GlassBlock &p) {
            const int dx=p.x-cx, dy=p.y-cy, dz=p.z-cz;
            return dx*dx+dy*dy+dz*dz;
        };
        return d2(a) < d2(b);
    });
    if (out.size() > 128) out.resize(128);
}
uint32_t hash32(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15;
    x *= 0x846ca68bU; x ^= x >> 16; return x;
}
float random01(uint32_t x) { return static_cast<float>(hash32(x)&0x00ffffffU)/16777215.0f; }
void segment(std::vector<Segment> &v, Vec3 a, Vec3 b, uint32_t c) { v.push_back({a,b,c}); }

void makeDrops(const GlassBlock &b, int face, float strength, float t, int amount, int style,
               std::vector<Segment> &tails, std::vector<Segment> &shine) {
    const uint32_t seed0 = hash32(static_cast<uint32_t>(b.x)*73428767U ^
        static_cast<uint32_t>(b.y)*912931U ^ static_cast<uint32_t>(b.z)*19349663U ^
        static_cast<uint32_t>(face)*83492791U);
    const uint32_t ca = static_cast<uint32_t>(std::clamp(78.0f*strength,0.0f,110.0f));
    const uint32_t sa = static_cast<uint32_t>(std::clamp(150.0f*strength,0.0f,210.0f));
    const uint32_t tailColor=(ca<<24)|0x0085B9D8;
    const uint32_t shineColor=(sa<<24)|0x00D9F4FF;
    const auto point=[&](float u,float v)->Vec3 {
        const float x=static_cast<float>(b.x), y=static_cast<float>(b.y), z=static_cast<float>(b.z);
        constexpr float inset=0.10f, off=0.006f;
        switch(face) {
            case 0: return {x+inset+u*0.80f,y+inset+v*0.80f,z-off};
            case 1: return {x+inset+u*0.80f,y+inset+v*0.80f,z+1.0f+off};
            case 2: return {x-off,y+inset+v*0.80f,z+inset+u*0.80f};
            default:return {x+1.0f+off,y+inset+v*0.80f,z+inset+u*0.80f};
        }
    };
    for(int i=0;i<amount;++i) {
        const uint32_t s=seed0+static_cast<uint32_t>(i*0x9e3779b9U);
        const float u=0.12f+random01(s)*0.76f;
        const float phase=std::fmod(random01(s^0x68bc21ebU)+t*(0.20f+random01(s^0x02e5be93U)*0.20f),1.0f);
        const float v=0.12f+(1.0f-phase)*0.72f;
        const float len=style==1?0.28f:0.09f+random01(s^0x967a889bU)*0.09f;
        segment(tails,point(u,std::min(0.94f,v+len)),point(u,v),tailColor);
        if(style==0) {
            const float w=0.012f+random01(s^0x4cf5ad43U)*0.008f;
            segment(shine,point(u-w,std::min(0.97f,v+0.025f)),point(u,v),shineColor);
            segment(shine,point(u+w,std::min(0.97f,v+0.025f)),point(u,v),shineColor);
        } else {
            segment(shine,point(u+0.008f,std::min(0.97f,v+len*0.55f)),point(u+0.008f,v+0.02f),shineColor);
        }
    }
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
    gTessBegin(tess,nullptr,4,static_cast<int>(v.size()*2),0);
    for(const auto &s:v) {
        const auto c=s.color;
        gTessColor(tess,((c>>16)&255)/255.f,((c>>8)&255)/255.f,(c&255)/255.f,((c>>24)&255)/255.f);
        gTessVertex(tess,s.a.x-cx,s.a.y-cy,s.a.z-cz);
        gTessVertex(tess,s.b.x-cx,s.b.y-cy,s.b.z-cz);
    }
    alignas(8) char meshData[0x58]{};
    gRenderMesh(ctx,tess,mat,meshData);
}
void drawGlass(void *renderer,void *ctx) {
    auto *mod=gMod.load(std::memory_order_acquire);
    if(!mod || !mod->isEnabled() || !valid(renderer) || !valid(ctx) ||
       !valid(gLocalPlayer.load(std::memory_order_acquire)) ||
       !gTessBegin || !gTessColor || !gTessVertex || !gRenderMesh || !gGetBlock) return;

    const float rain=gRainLevel.load(std::memory_order_acquire);
    const float thunder=gLightningLevel.load(std::memory_order_acquire);
    const int64_t wet=gLastWetMs.load(std::memory_order_acquire);
    const int64_t now=clockMs();
    const float dry=wet>0?std::clamp(1.0f-static_cast<float>(now-wet)/30000.0f,0.0f,1.0f):0.0f;
    const float strength=std::max(rain,dry*0.58f);
    if(strength<0.025f) return;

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
    if(glass.empty()||moved||region!=lastRegion||scanTime-lastScan>std::chrono::milliseconds(900)) {
        scanGlass(region,x,y,z,glass);
        lastX=x;lastY=y;lastZ=z;lastRegion=region;lastScan=scanTime;
    }
    if(glass.empty()) return;

    std::vector<Segment> tails,shine;
    tails.reserve(glass.size()*12);
    shine.reserve(glass.size()*24);
    const int amount=std::clamp(gDropAmount.load(std::memory_order_acquire),1,6);
    const int style=std::clamp(gDropStyle.load(std::memory_order_acquire),0,1);
    const float elapsed=static_cast<float>(now)/1000.0f;
    for(const auto &b:glass) {
        const std::array<BlockPos,4> outside{{
            {b.x,b.y,b.z-1},{b.x,b.y,b.z+1},{b.x-1,b.y,b.z},{b.x+1,b.y,b.z}
        }};
        for(int face=0;face<4;++face) {
            if(gIsSolid&&gIsSolid(region,&outside[face])) continue;
            makeDrops(b,face,strength*(thunder>0.2f?1.0f:0.85f),elapsed,amount,style,tails,shine);
        }
    }
    if(tails.empty()) return;
    ShaderColorGuard colorGuard(ctx);
    if(!colorGuard) return;
    drawSegments(ctx,tess,material,tails,camera.x,camera.y,camera.z);
    drawSegments(ctx,tess,material,shine,camera.x,camera.y,camera.z);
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
    builder.description("Simulates animated rain droplets and wet trails on nearby glass blocks.")
        .modId(mSelf.getId()).defaultEnabled(true)
        .onToggle([](std::string_view,bool enabled){if(auto *m=gMod.load())m->setEnabled(enabled);})
        .onConfigChanged([](std::string_view,std::string_view key,std::string_view value){if(auto *m=gMod.load())m->onConfigChanged(key,value);})
        .config("amount","Droplet amount",pl::modmenu::ConfigType::SliderInt,"3","1","6")
        .config("style","Rain style (0 Drops / 1 Streaks)",pl::modmenu::ConfigType::SliderInt,"0","0","1")
        .config("posX","HUD horizontal position",pl::modmenu::ConfigType::SliderFloat,"20","0","2000")
        .config("posY","HUD vertical position",pl::modmenu::ConfigType::SliderFloat,"82","0","2000");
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
        pl::modmenu::submitDrawCommands(kModuleId,{});
        return;
    }
    mWeatherState.store(0,std::memory_order_release);
    mHasSample.store(false,std::memory_order_release);
    if(!installWeatherHook()){
        mWeatherState.store(4,std::memory_order_release);
        mSelf.getLogger().warn("Weather signatures not found in libminecraftpe.so");
    }
    if(!installWorldHooks())mSelf.getLogger().warn("World glass rendering signatures not found; HUD only mode active");
    refreshOverlay();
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
    gRainLevel.store(0,std::memory_order_release);gLightningLevel.store(0,std::memory_order_release);
}
void WeatherGlassMod::removeWorldHooks(){
    std::lock_guard lock(mHookMutex);
    if(gRenderAddress)pl::memory::unhook(reinterpret_cast<void *>(gRenderAddress),reinterpret_cast<void *>(&renderDetour));
    if(gTickAddress)pl::memory::unhook(reinterpret_cast<void *>(gTickAddress),reinterpret_cast<void *>(&normalTick));
    gRenderAddress=0;gTickAddress=0;gOriginalRender=nullptr;gOriginalTick=nullptr;
    gTessBegin=nullptr;gTessColor=nullptr;gTessVertex=nullptr;gRenderMesh=nullptr;gGetBlock=nullptr;gIsSolid=nullptr;
}
void WeatherGlassMod::onWeatherSample(float rain,float lightning){
    const int state=lightning>0.2f?3:(rain>0.2f?2:1);
    const int old=mWeatherState.exchange(state,std::memory_order_acq_rel);
    const bool first=!mHasSample.exchange(true,std::memory_order_acq_rel);
    if(first||old!=state)refreshOverlay();
}
void WeatherGlassMod::setPosition(float x,float y){
    mPosX.store(std::clamp(x,0.0f,2000.0f),std::memory_order_release);
    mPosY.store(std::clamp(y,0.0f,2000.0f),std::memory_order_release);
    refreshOverlay();
}
void WeatherGlassMod::onConfigChanged(std::string_view key,std::string_view value){
    try{
        if(key=="amount"){gDropAmount.store(std::clamp(std::stoi(std::string(value)),1,6),std::memory_order_release);return;}
        if(key=="style"){gDropStyle.store(std::clamp(std::stoi(std::string(value)),0,1),std::memory_order_release);return;}
        const float v=std::stof(std::string(value));
        if(key=="posX")setPosition(v,mPosY.load(std::memory_order_acquire));
        else if(key=="posY")setPosition(mPosX.load(std::memory_order_acquire),v);
    }catch(...){mSelf.getLogger().warn("Ignored invalid Weather Glass setting: {}",key);}
}
void WeatherGlassMod::refreshOverlay(){
    if(!isEnabled()){pl::modmenu::submitDrawCommands(kModuleId,{});return;}
    const float x=mPosX.load(std::memory_order_acquire),y=mPosY.load(std::memory_order_acquire);
    const int state=mWeatherState.load(std::memory_order_acquire);
    std::string value;
    switch(state){case 1:value="Clear";break;case 2:value="Rain";break;case 3:value="Thunder";break;case 4:value="Weather API unavailable";break;default:value="Reading world weather...";break;}
    constexpr float w=158.0f,h=44.0f;
    std::vector<pl::modmenu::DrawCommand> c;c.reserve(4);
    pl::modmenu::DrawCommand bg;bg.type=pl::modmenu::DrawCommandType::RectFilled;bg.x=x;bg.y=y;bg.w=w;bg.h=h;bg.color=0xC5101D2B;c.push_back(std::move(bg));
    pl::modmenu::DrawCommand border;border.type=pl::modmenu::DrawCommandType::Rect;border.x=x;border.y=y;border.w=w;border.h=h;border.color=0x88A9E6F5;c.push_back(std::move(border));
    pl::modmenu::DrawCommand title;title.type=pl::modmenu::DrawCommandType::Text;title.x=x+10;title.y=y+4;title.w=w-20;title.h=13;title.size=9;title.color=0xFF9FD9F2;title.text="WEATHER GLASS";c.push_back(std::move(title));
    pl::modmenu::DrawCommand status;status.type=pl::modmenu::DrawCommandType::Text;status.x=x+10;status.y=y+18;status.w=w-20;status.h=21;status.size=15;status.color=0xFFF4FAFF;status.text=std::move(value);c.push_back(std::move(status));
    pl::modmenu::submitDrawCommands(kModuleId,c);
}
}
} // namespace weather_glass
