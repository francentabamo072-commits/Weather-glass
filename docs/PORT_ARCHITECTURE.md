# Weather Glass — Bedrock/LeviLauncher port architecture

**Target:** LeviLauncher Android 1.7.8, ARM64  
**Reference Java release:** Weather Glass 0.6.3 / Minecraft 1.21.1  
**Current port status at document creation:** investigation only; no implementation source modified.

## 1. Non-negotiable design goals

The port must preserve the Java mod's model:
- window surfaces are geometry, not simply block IDs;
- outside exposure is determined independently for every oriented glass sheet;
- rain, snow, frost, dust and breath are separate stateful systems;
- animation is simulated at a fixed update cadence and rendered from persistent surface state;
- connected windows share surfaces across block boundaries;
- visual output is pixel art at the original 16/32/64 resolutions;
- render state and simulation state have explicit lifecycle, bounded capacity and invalidation.

The native renderer must not invent visual effects to cover missing data. An unsupported shape/weather/provider is recorded as unsupported until implemented.

## 2. Platform/API findings

The current project uses the public Preloader Android API pinned to commit `cc08b40a31471d3e2dedb267f5f17b28da2b0604`, the revision selected for LeviLauncher Android 1.7.8. The public SDK surface includes mod lifecycle, logging/config, mod menu, input, memory hooks/patches and byte-signature/vtable resolution.

The inspected public `include/pl` headers do **not** expose a supported high-level Bedrock API for:
- reading block model baked quads/collision shapes;
- enumerating connected transparent block-face geometry;
- hooking block-model build through a stable typed interface;
- adding materials/textures to the block atlas;
- uploading dirty texture-atlas regions through a public renderer interface;
- injecting film quads into the native glass chunk mesh.

The existing implementation therefore uses private `libminecraftpe.so` signatures, object offsets and tessellator calls. These are build-specific internals and must be treated as unstable. The source already pins the matching Preloader ABI because the older 0.2.3 `ModuleInfo` layout is incompatible with the runtime's `onKeybind` member.

**Engineering consequence:** the Java chunk-mesh/atlas technique cannot be translated by calling an equivalent public Preloader function; no such public function was found. A closer Bedrock match requires reverse-engineered, version-gated hooks for the target game's glass mesh/material pipeline and atlas update path. If those internals cannot be identified and validated, the fallback is a separate render overlay with a known fidelity/performance ceiling. That fallback must be described honestly and must not be presented as equivalent to Java's chunk-mesh integration.

## 3. Proposed architecture

### A. Core simulation (engine-independent C++)

No Bedrock pointers or JNI types belong in this layer.

- `SurfaceKey`: world/session ID, dimension, oriented sheet plane, shape identity and connected-surface segment.
- `SurfaceGeometry`: block-local/world sheet extents, plane, orientation, top/bottom bounds, edge mask, transparent mask and lighting samples.
- `ConnectedSurfaceGraph`: joins adjacent compatible sheets across horizontal/vertical block seams; handles panes and multi-plane models as geometry segments.
- `WeatherSample`: precipitation kind/intensity, biome dryness/red-sand state, cold/altitude and optional season/weather-provider values.
- `ExposureResult`: open, reached-sky, rain/snow/dust flags, outside/inside orientation, top exposure and exposed-edge mask.
- `RainSurfaceSim`: faithful four-panel/strip state, persistent drops and trickles, spatial buckets, water-volume merging, pause/burst movement, wind lean, trail alpha and bounded populations.
- `SnowSurfaceSim`: persistent fixed-position flake objects and independent fade/removal lifecycle.
- `FrostField`: original edge-mask and corner-growth patterns, separate inside frost/rim field and optional fog field.
- `DustField`: normal/red palette, patina/grains/bottom pile and per-window clean mask.
- `BreathField`: localized breath patches, five-second fade, connected-window coverage and wipe state.
- `PixelFilm`: RGBA surface buffers at 16/32/64 resolution, dirty rectangles/strips and alpha-aware compositing.
- `SurfaceCache`: bounded LRU-like state with explicit dimension/world/chunk/model/config/weather invalidation.

The simulation is stepped at 20Hz (0.05s), matching the original simulation cadence. Rendering interpolates between completed simulation states; it does not advance physics.

### B. Bedrock adapter

The adapter is the only layer allowed to touch private Bedrock objects:
1. resolve the expected Minecraft build identity and ARM64 code fingerprint;
2. install hooks only when every required signature/guard matches that profile;
3. read player/camera/world/dimension and region data through build-specific accessors;
4. map block states to stable identifiers and geometry records;
5. query actual face occlusion, precipitation heightmap, biome precipitation and temperature where verified;
6. convert Bedrock glass geometry to `SurfaceGeometry`;
7. feed changes into the simulation/cache layer;
8. invalidate world/dimension/chunk/block surfaces when their owners change;
9. pass visible film batches to the renderer.

Raw offsets must be centralized in a versioned profile file and guarded. A failed profile match disables the affected feature safely; it must not call guessed offsets.

### C. Glass and window discovery

Start with explicit vanilla IDs for:
- glass, glass panes;
- all stained glass and stained panes;
- tinted glass.

Then add geometry-based support for modded windows only after Bedrock's mesh representation is understood. Name-substring detection may be an additional candidate filter, never the proof that a face exists or is transparent.

For each block, collect zero or more surface sheets per cardinal direction. Sheets include local plane, extents, transparent pixels/alpha and occlusion. Pane arm geometry and partial-height/partial-width custom windows need their own shape templates. Connect sheets only when planes/extents and neighbor edge geometry match within tolerance.

### D. Exterior exposure

The Bedrock exposure service must reproduce the Java logic's intent:
- check the immediate outside cell and face-level occlusion;
- reject another glass sheet/pane that closes the candidate outside lane;
- walk the outward weather lane and inspect the cell plus above-cell clearance;
- compare against a precipitation heightmap/sky exposure;
- compare sky-distance in both directions to decide the outside face;
- apply the original short-canopy/deep-obstruction semantics;
- compute top-surface exposure independently;
- compute window edge masks from adjacent connected glass.

If Bedrock lacks a reliable heightmap or face-shape API for a given block, mark the exposure result uncertain and do not silently classify all empty neighbor cells as rain-exposed.

### E. Rendering strategy

**Preferred route:** identify and hook Bedrock's chunk/block mesh build pipeline and texture/material atlas update path. Bake the film as an additional two-sided translucent layer attached to the same glass sheet, with the same face lighting and depth ordering. Upload only changed surface strips/patterns. This matches the Java architecture.

**Fallback route:** persistent prebuilt RGBA films rendered as batched textured quads in a separate world render pass. Cache vertex/index buffers and atlas pages; merge adjacent horizontal runs of pixels where alpha/color allows; update only dirty surfaces; avoid allocating a vector/canvas per face per frame. This is better than the present per-pixel quad reconstruction but is still not identical to a block-mesh/atlas integration. It can have ordering/occlusion/depth issues with glass, shader packs and modded geometry.

No rendering strategy is considered validated until an on-device image capture shows it from both sides of a window and across camera rotations.

### F. Per-weather systems

| System | Required port behavior | Persistent state |
|---|---|---|
| Rain Drops | weighted bead sizes, collision/volume merge, pause/burst runners, wind lean, water shedding, size-related trails, dry-out | drop, run, trail pixel state |
| Rain Streaks | separate trickle carries, width, speed, lateral wind steps, terminal beads/lifetimes | trickle and terminal bead lists |
| Snow | weighted 4-shape flake placement, no drifting, staggered fade/removal | flake positions, shapes, ages |
| Frost | four-edge masks, wavy edge reach, crystal/ice palettes, corner build-up, inside option | frost strength, mask, field |
| Dust | normal/red palettes, rim patina, grains, bottom build-up, wind exposure and long fade | per-surface dust and clean mask |
| Breath/fog | player proximity, localized accumulating patches, fade, wipe paths, connected window coverage | breath patches and fog coverage |
| Fog blur | optional postprocess only if depth/target integration is stable | postprocess resources and settings |

Weather source data is separate from the simulation. AUTO uses the local biome/weather result; optional season/wind integrations should be best-effort adapters and must not crash if their source mod is absent. Preview modes are development/config overrides, not a substitute for genuine local weather.

### G. Configuration

Retain the original setting model:
- rain amount, Drops/Streaks, 16/32/64;
- snow amount and detail;
- inside frost, breath, first-/third-person wipe;
- dust amount and detail;
- Auto / Always Rain / Always Snow / Always Dust;
- blur strength and fog/breath opacity/whiteness;
- frost rim styles;
- wind source selection;
- modded glass master/AUTO/CHOSEN/OFF and explicit block include/exclude;
- per-window no-weather exclusions.

Remove the weather-detection HUD completely. Debug-only counters must be behind an explicit developer setting and never appear as a normal gameplay HUD.

### H. Lifecycle, caching and performance

- Simulation tick: 20Hz fixed timestep; render may run independently.
- Only simulate near visible/relevant glass, with bounded active-surface count and explicit dormant/far static state.
- No 2,601-block scan every 120ms. Use nearby chunk/section change tracking if available; otherwise amortize bounded queries and cache by section.
- Preallocate per-surface buffers, drop/trickle pools and spatial buckets. No heap allocation in the inner per-frame draw loop.
- Cache geometry by block state/model identity and surface key.
- Use per-chunk/dimension/world generations to invalidate on block edits, chunk rebuild/unload, dimension change, world exit, reload and renderer/atlas recreation.
- All hook installation is transactional: either the required hook set is installed, or the mod logs the missing component and safely disables that path. Unhook before clearing callback state.
- Every cache/list has a maximum; purge far or invalid entries.
- Preserve renderer state with scoped guards and restore state on every exit path.
- Avoid writing to shared mutable simulation state from render callbacks; copy/snapshot the prepared batches under a safe synchronization scheme.

## 4. Accuracy matrix

| Feature | Java source known | Bedrock data path known | Port status |
|---|---|---|---|
| Vanilla glass IDs | Yes | Partial (prototype uses runtime block name) | Not complete |
| Custom window model geometry | Yes | No stable public API found | Not implemented |
| Outside-vs-inside side | Yes | Prototype heuristic only | Not complete |
| Rain Drops simulation | Yes | C++ render prototype only | Not ported faithfully |
| Rain Streaks simulation | Yes | Prototype visual variation only | Not ported faithfully |
| Snow persistent flakes | Yes | Prototype seeded texture only | Not ported faithfully |
| Frost edge masks | Yes | Prototype approximation | Not ported faithfully |
| Dust/brush clearing | Yes | Prototype dust texture only | Not implemented faithfully |
| Local/seasonal weather | Yes | Partial vanilla rain hook only | Not complete |
| Wind integration | Yes | No provider bridge | Not implemented |
| Breath/wipe/fog blur | Yes | Renderer/depth API unknown | Not implemented |
| Atlas/chunk-mesh integration | Yes | No public Preloader API found | Requires private engine research |

## 5. Build/test/release gates

1. Finish the engine-independent simulation port and deterministic unit tests.
2. Verify exact target Minecraft build and map hook signatures/offsets to that build.
3. Implement vanilla glass and exterior exposure with a debug capture harness.
4. Integrate persistent films into the best verified render path.
5. Port each weather system independently, comparing source PNGs and Java algorithm snapshots.
6. Add modded geometry, cleaning, breath/wipe and optional integrations.
7. Run a clean ARM64 CMake/NDK build and inspect the .levipack structure/manifest/ELF.
8. Device validation is mandatory for calling the package working. Without access to the Android device, all visual/runtime checks remain NOT TESTED; compilation and archive inspection cannot be substituted.

## 6. Immediate blockers/unknowns

- The exact Minecraft Bedrock version/build on the target device needs to match the signature profile; LeviLauncher 1.7.8 alone does not identify the exact `libminecraftpe.so` build.
- Need a reliable Bedrock block-shape/model query for glass and a safe chunk mesh/atlas integration point.
- Need verify which renderer hook works under the user's rendering backend and shader conditions.
- Need on-device testing for double-sided visibility, transparency ordering and glass material interactions.

These are concrete reverse-engineering tasks, not reasons to shrink the feature list. The implementation should keep working on them while marking unsupported portions explicitly.
