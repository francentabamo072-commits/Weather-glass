#include "mod/MyMod.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include <pl/ModMenu.hpp>
#include <pl/memory/Hook.hpp>
#include <pl/memory/Signature.hpp>

namespace weather_glass {
namespace {

constexpr std::string_view kModuleId = "weather_glass.weather_hud";
constexpr std::string_view kMinecraftLibrary = "libminecraftpe.so";

// Function signatures and prototypes are based on the public QYCottage/BedrockTools
// implementation: src/sdk/memory/Signatures.cpp and src/modules/player/weatherchanger.cpp.
constexpr std::string_view kWeatherTickSignature =
    "? ? ? A9 ? ? ? A9 FD 03 00 91 F3 03 00 AA ? ? ? F9 ? ? ? 39 ? ? ? 34 ? ? ? B9";
constexpr std::string_view kWeatherGetRainLevelSignature =
    "? ? ? F9 ? ? ? 39 ? ? ? 34 ? ? ? 2D 42 38 21 1E 40 08 20 1E 20 28 20 1E C0 03 5F D6 00 E4 00 2F C0 03 5F D6 ? ? ? BD C0 03 5F D6";
constexpr std::string_view kWeatherGetLightningLevelSignature =
    "? ? ? F9 ? ? ? 39 ? ? ? 34 ? ? ? 2D 42 38 21 1E 40 08 20 1E 20 28 20 1E C0 03 5F D6 00 E4 00 2F C0 03 5F D6 ? ? ? F9 ? ? ? 39";

using WeatherTickFn = void (*)(void *);
using WeatherLevelFn = float (*)(void *, float);

std::atomic<WeatherGlassMod *> gMod{nullptr};
WeatherTickFn gOriginalWeatherTick = nullptr;
WeatherLevelFn gGetRainLevel = nullptr;
WeatherLevelFn gGetLightningLevel = nullptr;
std::uintptr_t gWeatherTickAddress = 0;

void weatherTickDetour(void *weather) {
    if (gOriginalWeatherTick) {
        gOriginalWeatherTick(weather);
    }

    auto *mod = gMod.load(std::memory_order_acquire);
    if (!mod || !mod->isEnabled() || !weather || !gGetRainLevel || !gGetLightningLevel) {
        return;
    }

    const float rain = gGetRainLevel(weather, 1.0f);
    const float lightning = gGetLightningLevel(weather, 1.0f);
    if (!std::isfinite(rain) || !std::isfinite(lightning)) {
        return;
    }

    mod->onWeatherSample(rain, lightning);
}

} // namespace

WeatherGlassMod &WeatherGlassMod::instance() {
    static WeatherGlassMod mod;
    return mod;
}

WeatherGlassMod::WeatherGlassMod() : mSelf(*ll::mod::NativeMod::current()) {
    gMod.store(this, std::memory_order_release);
}

bool WeatherGlassMod::load() {
    mSelf.getLogger().info("Loading Weather Glass");

    pl::modmenu::ModuleBuilder builder(std::string(kModuleId), "Weather Glass");
    builder.description("Shows the current Minecraft world weather in a small glass-style HUD box.")
        .modId(mSelf.getId())
        .defaultEnabled(true)
        .onToggle([](std::string_view, bool enabled) {
            if (auto *mod = gMod.load(std::memory_order_acquire)) {
                mod->setEnabled(enabled);
            }
        })
        .onConfigChanged([](std::string_view, std::string_view key, std::string_view value) {
            if (auto *mod = gMod.load(std::memory_order_acquire)) {
                mod->onConfigChanged(key, value);
            }
        })
        .config("posX", "Horizontal position", pl::modmenu::ConfigType::SliderFloat, "20", "0", "2000")
        .config("posY", "Vertical position", pl::modmenu::ConfigType::SliderFloat, "82", "0", "2000");

    mMenuRegistered = builder.registerModule();
    if (!mMenuRegistered) {
        mSelf.getLogger().warn("Could not register Weather Glass in LeviLauncher's mod menu");
    }
    return true;
}

bool WeatherGlassMod::enable() {
    setEnabled(true);
    mSelf.getLogger().info("Weather Glass enabled");
    return true;
}

bool WeatherGlassMod::disable() {
    setEnabled(false);
    mSelf.getLogger().info("Weather Glass disabled");
    return true;
}

bool WeatherGlassMod::unload() {
    setEnabled(false);
    if (mMenuRegistered) {
        pl::modmenu::unregisterModule(kModuleId);
        mMenuRegistered = false;
    }
    gMod.store(nullptr, std::memory_order_release);
    mSelf.getLogger().info("Weather Glass unloaded");
    return true;
}

void WeatherGlassMod::setEnabled(bool enabled) {
    const bool previous = mEnabled.exchange(enabled, std::memory_order_acq_rel);
    if (previous == enabled && (!enabled || gWeatherTickAddress != 0)) {
        return;
    }

    if (!enabled) {
        removeWeatherHook();
        pl::modmenu::submitDrawCommands(kModuleId, {});
        return;
    }

    mWeatherState.store(0, std::memory_order_release);
    mHasSample.store(false, std::memory_order_release);
    if (!installWeatherHook()) {
        mWeatherState.store(4, std::memory_order_release);
        mSelf.getLogger().warn("Weather signatures were not found in libminecraftpe.so for this game build");
    }
    refreshOverlay();
}

bool WeatherGlassMod::installWeatherHook() {
    std::lock_guard lock(mHookMutex);
    if (gWeatherTickAddress != 0 && gOriginalWeatherTick) {
        return true;
    }

    const auto tickAddress = pl::memory::resolveSignature(kWeatherTickSignature, kMinecraftLibrary);
    const auto rainAddress = pl::memory::resolveSignature(kWeatherGetRainLevelSignature, kMinecraftLibrary);
    const auto lightningAddress = pl::memory::resolveSignature(kWeatherGetLightningLevelSignature, kMinecraftLibrary);

    if (!tickAddress || !rainAddress || !lightningAddress) {
        gGetRainLevel = nullptr;
        gGetLightningLevel = nullptr;
        gWeatherTickAddress = 0;
        return false;
    }

    void *original = nullptr;
    const int result = pl::memory::hook(
        reinterpret_cast<void *>(tickAddress),
        reinterpret_cast<void *>(&weatherTickDetour),
        &original);

    if (result != 0 || !original) {
        gGetRainLevel = nullptr;
        gGetLightningLevel = nullptr;
        gWeatherTickAddress = 0;
        return false;
    }

    gOriginalWeatherTick = reinterpret_cast<WeatherTickFn>(original);
    gGetRainLevel = reinterpret_cast<WeatherLevelFn>(rainAddress);
    gGetLightningLevel = reinterpret_cast<WeatherLevelFn>(lightningAddress);
    gWeatherTickAddress = tickAddress;
    return true;
}

void WeatherGlassMod::removeWeatherHook() {
    std::lock_guard lock(mHookMutex);
    if (gWeatherTickAddress != 0) {
        pl::memory::unhook(
            reinterpret_cast<void *>(gWeatherTickAddress),
            reinterpret_cast<void *>(&weatherTickDetour));
    }
    gWeatherTickAddress = 0;
    gOriginalWeatherTick = nullptr;
    gGetRainLevel = nullptr;
    gGetLightningLevel = nullptr;
}

void WeatherGlassMod::onWeatherSample(float rainLevel, float lightningLevel) {
    // The upstream Weather Changer uses 0.2f as the active intensity threshold.
    const int state = lightningLevel > 0.2f ? 3 : (rainLevel > 0.2f ? 2 : 1);
    const int oldState = mWeatherState.exchange(state, std::memory_order_acq_rel);
    const bool wasSampled = mHasSample.exchange(true, std::memory_order_acq_rel);
    if (!wasSampled || state != oldState) {
        refreshOverlay();
    }
}

void WeatherGlassMod::setPosition(float x, float y) {
    mPosX.store(std::clamp(x, 0.0f, 2000.0f), std::memory_order_release);
    mPosY.store(std::clamp(y, 0.0f, 2000.0f), std::memory_order_release);
    refreshOverlay();
}

void WeatherGlassMod::onConfigChanged(std::string_view key, std::string_view value) {
    try {
        const float parsed = std::stof(std::string(value));
        if (key == "posX") {
            setPosition(parsed, mPosY.load(std::memory_order_acquire));
        } else if (key == "posY") {
            setPosition(mPosX.load(std::memory_order_acquire), parsed);
        }
    } catch (...) {
        mSelf.getLogger().warn("Ignored invalid Weather Glass setting: {}", key);
    }
}

void WeatherGlassMod::refreshOverlay() {
    if (!isEnabled()) {
        pl::modmenu::submitDrawCommands(kModuleId, {});
        return;
    }

    const float x = mPosX.load(std::memory_order_acquire);
    const float y = mPosY.load(std::memory_order_acquire);
    const int state = mWeatherState.load(std::memory_order_acquire);

    std::string value;
    switch (state) {
        case 1: value = "Clear"; break;
        case 2: value = "Rain"; break;
        case 3: value = "Thunder"; break;
        case 4: value = "Weather API unavailable"; break;
        default: value = "Reading world weather..."; break;
    }

    constexpr float width = 158.0f;
    constexpr float height = 44.0f;
    std::vector<pl::modmenu::DrawCommand> commands;
    commands.reserve(4);

    pl::modmenu::DrawCommand background;
    background.type = pl::modmenu::DrawCommandType::RectFilled;
    background.x = x;
    background.y = y;
    background.w = width;
    background.h = height;
    background.color = 0xC5101D2B;
    commands.push_back(std::move(background));

    pl::modmenu::DrawCommand outline;
    outline.type = pl::modmenu::DrawCommandType::Rect;
    outline.x = x;
    outline.y = y;
    outline.w = width;
    outline.h = height;
    outline.color = 0x88A9E6F5;
    commands.push_back(std::move(outline));

    pl::modmenu::DrawCommand title;
    title.type = pl::modmenu::DrawCommandType::Text;
    title.x = x + 10.0f;
    title.y = y + 4.0f;
    title.w = width - 20.0f;
    title.h = 13.0f;
    title.size = 9.0f;
    title.color = 0xFF9FD9F2;
    title.text = "WEATHER";
    commands.push_back(std::move(title));

    pl::modmenu::DrawCommand status;
    status.type = pl::modmenu::DrawCommandType::Text;
    status.x = x + 10.0f;
    status.y = y + 18.0f;
    status.w = width - 20.0f;
    status.h = 21.0f;
    status.size = 15.0f;
    status.color = 0xFFF4FAFF;
    status.text = std::move(value);
    commands.push_back(std::move(status));

    pl::modmenu::submitDrawCommands(kModuleId, commands);
}

} // namespace weather_glass
