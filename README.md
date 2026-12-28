# Weather Glass

Weather Glass is a client-side Minecraft Bedrock visual mod for LeviLauncher Android.

## Features in 1.2.1

- Rain beads are now filled, rounded multi-band droplets with wider translucent trails instead of thin wire-like strokes.
- Snowflakes and frost details are rendered as filled ribbons too.

- No weather-status HUD; weather is detected internally only to drive the glass effects.
- Animated mixed-size water beads, stop-start movement, highlights and running trails on nearby exposed full glass blocks.
- Two rain styles: Drops and Streaks.
- Three particle density presets: Vanilla (16x), Detailed (32x), and Very Detailed (64x), plus a base amount control.
- Snowfall-inspired white flakes attached to exposed glass, icy frost branches growing inward from the edges, and a thin snow lip along the bottom.
- Rain effects fade after about 30 seconds; snow and frost fade more slowly after precipitation stops.
- An on/off toggle and effect settings in LeviLauncher's Mod Menu.

## Scope and limitations

This is a Bedrock-side implementation inspired by the Minecraft Java Weather Glass concept, not a binary or source port. It currently targets full glass blocks, not glass panes. Rain and snow effects are procedural world-space line geometry, not actual block textures or a port of the reference mod's particle engine.

Cold-weather detection uses nearby snow and ice block states as a lightweight local hint. Snow/frost activation can therefore be missed in a cold biome when no snow or ice blocks are present in the scanned area. Canopy exposure is approximated by checking for a solid block three blocks above the glass. Connected droplets are visually approximated across the rendered glass faces; exact cross-pane fluid simulation is not implemented.

The renderer scans a limited area around the player and draws translucent effects on exposed glass faces. It uses runtime-resolved Minecraft signatures and BedrockTools-derived object layouts. Those layouts and signatures must be validated in-game for each supported Bedrock build.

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
