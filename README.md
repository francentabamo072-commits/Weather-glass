# Weather Glass

Weather Glass is a client-side Minecraft Bedrock visual mod for LeviLauncher Android.

## Features in 1.3.0

- Weather HUD removed; weather is sampled internally to drive window effects.
- A pixel-grid renderer produces square, pixel-art drops and trails at Vanilla (16x), Detailed (32x), and Very detailed (64x) resolutions.
- Rain supports Drops and Streaks styles, mixed droplet sizes, nearby drop merging, trails and deterministic movement that can flow across adjacent glass-block boundaries.
- Detects glass blocks and glass panes, including stained, tinted, hardened and namespaced glass variants.
- Short-canopy rain approximation: one- and two-block cover can still receive slanted rain; deeper cover is sheltered.
- Snow and frost: edge-growing frost with heavier corners, individual sticking flakes, snow buildup along the bottom and a cold-biome/high-altitude frost baseline.
- Interior frost and breath-fog controls. Breath marks form when the camera is close to cold glass and fade over several seconds.
- Dust-storm effect in dry biomes during thunderstorms, with ordinary sand or red sand in badlands; dust accumulates on the frame, glass and bottom edge, then clears over a few minutes.
- Independent amount and detail controls for rain, snow and dust, plus frost-inside and breath toggles.

## Fidelity and platform notes

This is a native Bedrock/LeviLauncher implementation inspired by the Java Weather Glass feature set, not a byte-for-byte Java/Fabric renderer port. Rendering is built from filled pixel quads in the Bedrock world render path. The original Java mod builds its effects into the glass chunk mesh and updates its atlas textures; Bedrock's render path and material system differ.

The current 1.3.0 implementation is a substantial visual/simulation rewrite, but some interactions remain approximations:
- Connected drops are seeded across adjacent panes/blocks for seam continuity; the rain model is not yet a fully persistent fluid solver across arbitrary window shapes.
- Pane orientation is inferred from neighboring blocks; complex pane junctions may need additional geometry checks.
- Biome temperature and world time are read through runtime-resolved Bedrock signatures; these signatures and layouts need in-game validation on the target Bedrock build.
- Dust storms have no universal vanilla Bedrock storm event, so the current trigger is a thunderstorm in a detected dry biome.
- Canopy direction and wind are approximated; Particle Rain integration is not implemented.
- Custom modded glass is detected by block identifiers ending in `glass` or `glass_pane`; unusual modded identifiers or custom geometry may need explicit support.
- Performance and visual parity must be checked on-device at each detail level.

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

A successful GitHub Actions run verifies compilation and `.levipack` packaging. It does not prove that runtime signatures resolve or that the visual effects work correctly inside Minecraft. In-game testing is required on 26.70 and 26.71 separately, including glass panes and higher detail settings.
