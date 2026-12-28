# Weather Glass

Weather Glass is a client-side Minecraft Bedrock visual mod for LeviLauncher Android.

## Features in 1.3.1

- No weather-status HUD.
- Pixel-grid rain at Vanilla (16x), Detailed (32x) and Very detailed (64x) resolutions.
- Two rain styles: Drops and Streaks. Droplets have mixed sizes, pixel-stepped stop/start travel, coalescence and trails roughly matching each bead's width.
- Weather is drawn only on exterior-facing glass surfaces. The interior side of an enclosed window is not treated as outdoors; optional inside frost is rendered separately.
- Glass detection refreshes every 120 ms so newly placed glass appears without waiting for a long stale scan.
- Glass blocks and panes, including stained, tinted, hardened and namespaced glass variants.
- Snowflakes remain attached to fixed pixel positions while snowing and fade individually after snowfall stops; frost stays anchored to the glass edges and grows thicker in corners.
- Bottom snow buildup on the outside, optional interior frost and breath condensation.
- Dust-storm deposits for dry biomes, including red-sand colors in badlands.
- Independent rain, snow and dust amounts/detail controls, plus Auto / Always Rain / Always Snow / Always Dust preview modes.

## Platform fidelity notes

This is a Bedrock/LeviLauncher adaptation of the Weather Glass feature set, not a binary port of the Java renderer. It uses the Bedrock world-render path and draws pixel quads on the exterior glass face. Face exposure is inferred from neighboring blocks, ceiling clearance and overhang depth. Complex window architecture, unusual pane junctions and modded custom block geometry still require in-game verification.

## Target

- Minecraft Bedrock 1.26.x manifest family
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

The SDK is pinned to the exact Preloader commit bundled with LeviLauncher Android v1.7.8. Do not replace this with the older `0.2.3` release: its `pl::modmenu::ModuleInfo` predates the `onKeybind` callback field, which changes the C++ structure layout and can crash inside `registerModule()` when used with newer launcher runtimes.

## Testing note

A successful Actions run verifies compilation and packaging, not the actual in-game look. The updated surface classification, scan latency, snowflake anchoring and rain simulation need on-device testing with the user's current Bedrock version.
