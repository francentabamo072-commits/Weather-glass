# Weather Glass Bedrock Port — Phase 2 Architecture Proposal

**Target:** LeviLauncher Android 1.7.8 / ARM64  
**Status:** Design proposal based on the inspected Preloader API and current project code. No renderer rewrite has been made in this phase.

## 1. Platform boundary

The Android native-mod path uses the Preloader SDK. The documented API supplies native-mod lifecycle, configuration, Mod Menu, and function-hook facilities. It does not document a stable public Bedrock block-render/chunk-mesh extension point equivalent to the original Java mod's mesh integration.

Therefore the original implementation's ideal rendering strategy—write the effect into the glass chunk mesh/animated atlas—cannot be assumed available through the public Preloader API. A native hook into Bedrock's internal chunk meshing or texture-animation path may be possible, but it is version-specific reverse engineering and requires verified signatures, object layouts, and chunk invalidation behavior.

The current LevelRenderer detour is a fallback overlay approach, not a faithful equivalent. It should not be expanded until a render-path prototype establishes correct depth, alpha, ordering, camera behavior, and lifecycle safety.

## 2. Proposed subsystems

### A. Surface discovery

Maintain a bounded cache keyed by dimension + block position + face. A surface record should include:
- Block identifier and render shape/material classification.
- Exact face plane and UV basis.
- Pane orientation or custom geometry mask.
- Adjacent connected-glass surface links.
- Exterior exposure result and the reason for that result.
- Chunk/world generation token for invalidation.

Do not scan a large cuboid every render callback. Prefer chunk/section-local discovery when the renderer exposes a safe block iteration or meshing callback. Otherwise use a low-frequency, movement-triggered bounded scan with a strict per-tick work budget and a cache invalidated by block/world changes.

### B. Exterior exposure

Treat each candidate glass face independently. The test must distinguish:
- Face open to the exterior.
- Face looking into an enclosed room.
- Face protected by a short canopy.
- Face protected by a deep porch/roof.
- Face adjacent to another glass segment.
- Face in a custom partial shape.

A candidate approach is directional visibility/exposure sampling from the face outward plus a roof/sky obstruction query. Short-canopy slant allowance must be a separate rule; a simple air-next-to-glass test is insufficient. Exposure should be cached and invalidated when blocks in the tested neighborhood change.

A face on the outside of a house is weather-facing; its opposite room-facing face must not receive rain. If both sides are genuinely outdoors (freestanding glass), both may be weather-facing.

### C. Connected glass topology

Build connected surface components, not just independent block quads. Each component has a continuous 2D surface coordinate system and per-block transform. This permits a droplet to cross a seam without resetting its position or velocity. Pane and custom-shape geometry must use actual collision/render shape data if available; adjacency heuristics alone cannot accurately support framed windows or doors.

### D. Weather inputs

Separate weather sampling from visual simulation. A weather provider should return local rain, snowfall, wind, temperature, time-of-day, and dry-storm intensity for a surface location. Prefer actual local climate/season APIs if discoverable; otherwise label vanilla-weather inference as an approximation. Do not infer snow from biome temperature alone when the game is actually producing rain or a modded season is active.

### E. Rain simulation

Use persistent, bounded simulation state:
- Stable droplet ID and world/component location.
- Position, radius/mass, velocity, wetness, and trail history.
- Deterministic spawn seed, but simulation updates occur on ticks.
- Collision/merge broad phase using a small spatial grid per connected surface.
- Merge conserves approximate area/mass and transfers momentum/velocity.
- Movement uses the reference's stepped cadence; trails are generated from the droplet's path and match its width.
- Crossing a block edge remaps the same droplet into the neighbor's surface coordinates.
- Evict state when dry lifetime expires, glass is removed, or its component is invalidated.

Drops and Streaks should be rendering styles over the same rain model, unless source inspection proves the original uses separate models.

### F. Snow, frost, dust, breath

- Snowflake positions are stable surface-local coordinates with individual age/fade.
- Snow accumulation is a static surface-local bottom profile, weighted toward corners.
- Frost is a persistent edge-distance field with stronger corner growth and climate/time-driven growth/thaw.
- Dust uses a persistent deposit field with frame, grains, patina and bottom heaps; red sand follows local biome material.
- Breath is a short-lived local fog field tied to player proximity and view direction, with a five-second fade target.

These are independent layers and must not cause rain simulation state to be reset.

### G. Rendering

Preferred order:
1. Prototype safe integration into the glass chunk mesh or the game's animated block-atlas update path.
2. Verify transparent sorting, depth testing, stained/tinted glass, particles behind glass, shaders, and chunk rebuild invalidation.
3. If internal hooks are required, isolate them in a version-specific adapter with signature validation and fail-closed behavior.
4. Only retain a separate overlay pass if it passes depth/alpha/order tests and is the best available supported option.

Avoid per-frame canvas allocation. Cache static snow/frost/dust masks and generate dynamic rain geometry into reusable bounded buffers. Batch all visible effects into as few draw submissions as possible.

### H. Lifecycle, configuration, and safety

- Reset caches and simulation when world, dimension, renderer, or player identity changes.
- Remove hooks on disable/unload and guard callbacks against stale objects.
- No raw offset should be used without a documented version-specific layout check.
- Keep configuration for rain/snow/dust amount and detail, Drops/Streaks, inside frost, breath, and Auto/Always weather preview.
- The weather-detection HUD must not be created. Mod Menu settings are not a weather HUD.

## 3. Feasibility matrix

| Feature | Bedrock feasibility | Main constraint |
|---|---|---|
| Vanilla glass/stained/tinted glass | High | Correct block IDs and render surfaces |
| Glass panes | Medium–high | Pane shape/orientation and junction geometry |
| Exterior-only rain | Medium | Reliable exposure and roof/porch classification |
| Persistent drops and merges | High | CPU budget and stable simulation lifecycle |
| Cross-block droplet continuity | Medium–high | Connected surface topology |
| 16x/32x/64x pixel rendering | High | GPU batching and transparency |
| Snowflake anchoring/fade | High | Per-surface state and cleanup |
| Frost growth/thaw | High | Climate/time inputs and texture field |
| Dust and red-sand deposits | Medium | Local storm and biome/weather data |
| Breath condensation | Medium | Player-to-glass distance and camera state |
| Third-party custom glass shapes | Low–medium | No confirmed public geometry API |
| Original chunk-mesh integration | Unknown | No documented Preloader mesh hook |

## 4. Required prototype gates before implementation

1. Prove a version-checked way to enumerate visible glass surfaces without unbounded world scans.
2. Prove exact face coordinates for blocks and panes.
3. Prove exterior/interior classification against enclosed rooms, free-standing glass, short canopies, and deep porches.
4. Prove a render hook can draw a test quad with correct depth, alpha, and transparency on LeviLauncher 1.7.8.
5. Measure render cost on ARM64 and confirm no allocation growth across repeated world transitions.
6. Inspect the original Java source/JAR and replace all documented-behavior assumptions with verified algorithm/asset details.

No feature should be marked complete merely because its code compiles.
