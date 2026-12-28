#pragma once

#include <atomic>
#include <mutex>
#include <string_view>

#include <pl/Mod.hpp>

namespace weather_glass {

class WeatherGlassMod {
  public:
    static WeatherGlassMod &instance();

    WeatherGlassMod();

    bool load();
    bool enable();
    bool disable();
    bool unload();

    void setEnabled(bool enabled);
    [[nodiscard]] bool isEnabled() const noexcept {
        return mEnabled.load(std::memory_order_acquire);
    }
    void setPosition(float x, float y);
    void onWeatherSample(float rainLevel, float lightningLevel);
    void onConfigChanged(std::string_view key, std::string_view value);

  private:
    bool installWeatherHook();
    void removeWeatherHook();
    void refreshOverlay();

    ll::mod::NativeMod &mSelf;
    std::atomic<bool> mEnabled{false};
    std::atomic<bool> mHasSample{false};
    std::atomic<int> mWeatherState{0}; // 0 waiting, 1 clear, 2 rain, 3 thunder, 4 unavailable
    std::atomic<float> mPosX{20.0f};
    std::atomic<float> mPosY{82.0f};
    std::mutex mHookMutex;
    bool mMenuRegistered{false};
};

} // namespace weather_glass
