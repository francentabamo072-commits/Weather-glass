# Weather Glass Bedrock Port — Phase 1 Investigation

**Target:** LeviLauncher Android 1.7.8, ARM64 (arm64-v8a)  
**Bedrock implementation repository:** francentabamo072-commits/Weather-glass  
**Original project:** Weather Glass by DuffoPuffo  
**Investigation status:** Public behavior and current Bedrock code inspected; original Java source not located in public project links or GitHub search.

## 1. Sources inspected

- Original CurseForge project page and current 0.6.3 release notes.
- Original project description, settings tables, performance notes, and known limitations.
- Existing Bedrock repository README, src/mod/MyMod.cpp, src/mod/MyMod.h, src/mod/Config.cpp, CMakeLists.txt, package script, workflow, and manifest template.
- LeviLauncher Android native-mod documentation and the Preloader Android Mod Menu / hook API documentation.

The CurseForge project's Links section contains no source-repository link. A GitHub search for the project/creator did not locate an official Java source repository. The downloadable release is identified as weatherglass-0.6.3-1.21.1-fabric.jar (681.3 KB), but its contents have not been obtained or decompiled in this investigation.

## 2. Original behavior established from official project documentation

The following describes documented observable behavior, not a claim that Java implementation internals have been inspected.

### Glass and weather exposure

- Vanilla glass blocks, glass panes, stained glass, and tinted glass are supported.
- Rain appears on the weather-facing exterior side of glass.
- Rain reaches windows under a short one- or two-block canopy; deep porches remain dry.
- Connected window sections behave as one visual surface: drops can continue across block edges, sideways and downward.
- Version 0.6.3 adds shape-aware support for glass portions of third-party windows, doors, and trapdoors, with an opt-in setting for third-party glass.
- Version 0.6.3 adds local-weather/season integration so windows respond to weather actually occurring at their location.

### Rain

- Mixed-size drops land, merge with drops in their path, run down in irregular/jerky steps, and leave trails as wide as the moving drop.
- Drops can continue into neighboring glass blocks.
- Styles: Drops and Streaks.
- Wet glass dries in approximately 30 seconds after rain ends.
- Detail levels: 16x, 32x, and 64x pixels per block.
- Amount levels: Off, Light, Normal, Heavy.

### Snow and frost

- In cold biomes and high mountain areas, frost grows inward from window edges and is thicker at corners.
- Frost grows more at night and while it snows, then slowly thaws.
- Snowflakes stick to fixed positions on the glass and disappear individually after snowfall ends.
- Snow accumulates along the bottom edge, heaped toward corners, on the outside.
- Interior frost is optional.

### Dust and breath

- Dust storms in dry biomes deposit sand along the frame, as a light surface patina, in grains, and in bottom heaps.
- Badlands deposits are red; dust fades a few minutes after the storm.
- Breath fog appears when the player is close to cold/frosted glass, grows with successive breaths, and fades in about five seconds after moving away. It can be disabled.

### Performance and known limitations

- Original project documentation says its effects are integrated into the glass chunk mesh and animated like vanilla animated textures, rather than drawn in a separate render pass.
- Distant inactive windows are left still; no effect is drawn when weather is clear and glass is dry.
- Documented known issues include some four-pane junction glitches and stale exposure after a roof is built in another chunk section until the chunk rebuilds.
- The 0.6.3 notes describe batched GPU submission and fixes for transparency, stained/tinted glass, broken glass cleanup, and compatibility with some renderers.

## 3. What the existing Bedrock code currently does

The current implementation is a useful experimental baseline, but it is not a source-faithful port.

- Finds nearby glass using a 17 x 17 x 9 block scan, refreshed at a 120 ms interval, and caps the result at 112 glass blocks.
- Detects block names through hard-coded object offsets and suffix matching.
- Classifies exterior faces using adjacent-block solidity, a vertical clearance check, and a short horizontal overhang heuristic.
- Infers pane orientation from neighboring glass/solid blocks.
- Generates pixel canvases and pixel quads during the render callback.
- Reconstructs rain positions from deterministic hashes plus elapsed time. Merging happens during each draw, rather than as persistent per-droplet simulation state.
- Uses fixed deterministic snowflake positions, edge frost, bottom snow buildup, frame/grain dust, and a short-lived breath mark.
- Submits a separate pixel-quad mesh after the original render callback.
- Uses signature scanning and raw object offsets for Bedrock internals, including renderer, player, dimension, region, camera, and shader-color state.

### Specific mismatches and risks

1. **No persistent droplet state:** the current drops are regenerated from time and merged during drawing. That is not equivalent to a persistent simulation where drops land, gain mass, move, collect other drops, and cross block boundaries.
2. **Cross-block continuity is approximate:** deterministic neighboring samples can look continuous, but they do not transfer a live droplet's state across a shared surface.
3. **Exterior detection is heuristic:** it is not a full weather-exposure or shape-aware surface query. It cannot reliably classify arbitrary custom window geometry.
4. **World scan cost:** 2,601 block lookups every 120 ms plus per-face exposure checks can be expensive on Android.
5. **Render-path cost:** per-face pixel-canvas allocations and a potentially large vector of quads occur in the render callback.
6. **ABI fragility:** hard-coded structure offsets and byte signatures can break with a Bedrock update, and shader state is modified through raw offsets.
7. **Feature gap vs 0.6.3:** third-party shaped glass, doors/trapdoors, local weather and seasons, third-party glass opt-in, and some renderer/transparency behavior are not established in this Bedrock implementation.
8. **Dust simulation:** the current Bedrock implementation derives dust from biome hints and storm levels; its exact correspondence to the original dust-storm model is unverified.

## 4. Source-level facts that remain unverified

Without the original source archive or repository, it is not possible to truthfully confirm:
- Java classes and methods responsible for glass detection and surface selection.
- Exact per-droplet spawn distributions, movement thresholds, collision/merge equations, trail lifetime, and neighbor-transfer rules.
- Exact frost growth/thaw equations, snowflake lifecycle, dust texture generation, and breath accumulation curves.
- Original texture atlas layout, pixel masks, palette values, and resource/config defaults beyond those stated in public documentation.
- Internal chunk-mesh invalidation and animation implementation details.

The current public documentation is sufficient to define visible behavior, but not to claim source-code parity.

## 5. Authorization note

The project owner has been reported by the user as having granted permission to reuse code and assets. Development will proceed on that stated authorization. The public CurseForge license page currently displays PolyForm Shield 1.0.0 and a restriction on competing ports; this report records that public metadata separately from the user's report of direct permission.

## 6. Phase 1 conclusion

**PARTIALLY COMPLETE — behavior research complete; source-level reverse engineering incomplete.**

To finish a faithful source-level port, the original source archive/repository or the exact 0.6.3 JAR must be supplied for inspection. Until then, implementation must be based on documented behavior and clearly labeled reverse-engineering assumptions, not invented claims about Java internals.
