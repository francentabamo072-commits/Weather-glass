# Weather Glass

Weather Glass is a client-side Minecraft Bedrock visual mod for LeviLauncher Android.

## Features in 1.1.0

- Detects Clear, Rain, and Thunder weather.
- Draws animated blue-white water drops and sliding trails on nearby exposed full glass blocks.
- Keeps a short wet-after-rain fade (approximately 30 seconds).
- Offers Drops and Streaks rendering styles and a configurable droplet amount.
- Includes an optional compact weather-status HUD, with position controls.
- Includes an on/off toggle in LeviLauncher's Mod Menu.

## Scope

This is a Bedrock-side implementation inspired by the Minecraft Java Weather Glass concept, not a binary or source port. Version 1.1.0 implements the first rain-on-glass pass for full glass blocks. Glass panes, snow accumulation, frost growth, and exact Java-mod visual/physics parity are not implemented yet.

The glass renderer scans a limited area around the player and draws translucent world-space line effects on nearby exposed glass faces. It uses runtime-resolved Minecraft signatures and BedrockTools-derived object layouts. Those layouts and signatures must be validated in-game for each supported Bedrock build.

## Target

- Minecraft Bedrock 1.26.x manifest family (intended for 26.70 and 26.71)
- LeviLauncher Android native mods
- Android NDK 28.2.13676358
- Preloader Android commit `cc08b40a31471d3e2dedb267f5f17b28da2b0604` (the revision bundled with LeviLauncher Android v1.7.8)
- C++20 and CMake

## Build

GitHub Actions builds the Android arm64-v8a package and uploads the `.levipack` as a workflow artifact.

To build locally with Android SDK, NDK 28.2.13676358, CMake 3.22+, Ninja, and PowerShell, run:

    ./scripts/package.ps1 -Abi arm64-v8a

The package is written to build-arm64-v8a/.

## Preloader ABI compatibility

The SDK is pinned to the exact Preloader commit bundled with LeviLauncher Android v1.7.8. Do not replace this with the older `0.2.3` release: its `pl::modmenu::ModuleInfo` predates the `onKeybind` callback field, which changes the C++ structure layout and can crash inside `registerModule()` when used with newer launcher runtimes. Re-pin the SDK to the matching Preloader submodule revision whenever targeting a different launcher build.

## Testing note

A successful GitHub Actions run verifies compilation and `.levipack` packaging. It does not prove that runtime signatures resolve or that the glass effects render correctly inside Minecraft. In-game testing is still required on 26.70 and 26.71 separately.
