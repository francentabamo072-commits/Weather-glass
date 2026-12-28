# Weather Glass

Weather Glass is a small glass-style Minecraft Bedrock weather HUD for LeviLauncher Android.

## Features

- Shows the current Minecraft world weather: Clear, Rain, or Thunder.
- Small translucent blue glass-style HUD panel.
- On/off toggle in LeviLauncher's Mod Menu.
- Adjustable horizontal and vertical HUD position.
- Uses runtime-resolved Minecraft weather functions rather than fixed absolute addresses.

## Target

- Minecraft Bedrock 1.26.x manifest family (intended for 26.70 and 26.71)
- LeviLauncher Android native mods
- Android NDK 28.2.13676358
- Preloader Android commit `cc08b40a31471d3e2dedb267f5f17b28da2b0604` (the revision bundled with LeviLauncher Android v1.7.8)
- C++20 and CMake

## Build

GitHub Actions builds the Android arm64-v8a package and uploads the .levipack as a workflow artifact.

To build locally with Android SDK, NDK 28.2.13676358, CMake 3.22+, Ninja, and PowerShell, run:

    ./scripts/package.ps1 -Abi arm64-v8a

The package is written to build-arm64-v8a/.

## Weather access

The hook signatures and callable prototypes are based on the public QYCottage/BedrockTools implementation:

- WeatherTick: void (*)(void*)
- WeatherGetRainLevel: float (*)(void*, float)
- WeatherGetLightningLevel: float (*)(void*, float)

Weather intensity is sampled after the original world-weather tick. A lightning level above 0.2 is labelled Thunder; otherwise rain above 0.2 is labelled Rain; otherwise the weather is Clear. If a signature cannot be resolved for the installed game binary, the HUD reports that the weather API is unavailable instead of guessing.

## Testing note

A successful GitHub Actions run verifies compilation and .levipack packaging. It does not prove that runtime signatures resolve or that the HUD renders correctly inside Minecraft. In-game testing is still required on 26.70 and 26.71 separately.

## Preloader ABI compatibility

The SDK is pinned to the exact Preloader commit bundled with LeviLauncher Android v1.7.8. Do not replace this with the older `0.2.3` release: its `pl::modmenu::ModuleInfo` predates the `onKeybind` callback field, which changes the C++ structure layout and can crash inside `registerModule()` when used with newer launcher runtimes. Re-pin the SDK to the matching Preloader submodule revision whenever targeting a different launcher build.
