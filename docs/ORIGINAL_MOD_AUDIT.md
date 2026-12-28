# Weather Glass 0.6.3 — original implementation audit

**Audit date:** 2026-12-29  
**Reference release:** Weather Glass 0.6.3 for Minecraft 1.21.1, Fabric  
**CurseForge project:** 1757481  
**CurseForge file:** 10608890  
**Original project:** https://www.curseforge.com/minecraft/mc-mods/weather-glass  
**Original required notice:** Copyright (c) 2026 DuffoPuffo (https://www.curseforge.com/minecraft/mc-mods/weather-glass)

This audit is based on the exact published JAR (SHA-256: `97b78a06e23fef3e11a20fd76050d33b320d397d3d7b1730f51610a8c259ef35`), its extracted resources, and CFR 0.152 decompilation. It is not based only on the marketing description. Source names in this report refer to the decompiled classes contained in that JAR. The original permission for this Bedrock port and reuse of source/assets has been granted to the project maintainer by the original owner, as communicated by the maintainer.

## 1. Release contents and verified scope

The JAR identifies itself as `weatherglass`, version `0.6.3+1.21.1-fabric`, client-only, for Minecraft `~1.21.1` and Fabric API. It contains 48 Java classes, shader resources and 1,416 RGBA PNG block-film assets. The PNGs are 16×16, 32×32 and 64×64 and are actual film texture frames/patterns, not generic particle sprites.

Asset families include:
- rain and top-surface rain;
- snow;
- outside frost, inside frost and frost rims;
- normal dust, red dust and dust-cleaned window textures;
- fog/breath runs.

The release also contains a custom fog-blur postprocess shader and language resources. The JAR embeds `LICENSE_Weather Glass`; the derived port must retain the original required copyright notice and provide the license text/URL.

## 2. Glass identification and geometry

### Built-in blocks
`GlassBlocks` identifies normal glass blocks and panes, tinted glass, and all stained-glass colors and panes. It also recognizes interoperability tags such as `c:glass_blocks`, `c:glass_panes`, `c:glass`, `forge:glass` and `forge:glass_panes`.

### Other-mod blocks
The original has a deliberate discovery/configuration system for additional glass/window blocks. It tracks candidate blocks, mod ownership and seen blocks, then supports AUTO, CHOSEN and OFF states per mod plus explicit per-block include/exclude choices. A candidate can be a transparent full block, pane, or a modded window-like block/door/trapdoor. It does not rely only on a name ending in `glass`.

### Baked model geometry
`GlassShape` reads baked block-model quads and samples their sprite alpha mask to determine whether a face is actually see-through. It extracts oriented surface sheets (plane, horizontal extents, vertical extents, lower/upper bounds and lift), recognizes paired front/back glass planes, rejects small/occluded internal sheets, and joins continuous geometry over neighboring blocks. Standard panes are represented using their actual pane arms and planes (approximately 0.4375 and 0.5625 block offsets); custom block shapes can have multiple independent sheets.

**Implication:** true support for modded windows requires face geometry and transparency analysis, not an ID-name heuristic. The Bedrock target will need a geometry adapter that can describe one or more oriented sheets per block.

## 3. Exterior exposure and indoor/outdoor choice

`RainExposure` evaluates each oriented face separately:
1. Test the cell immediately outside the face. A solid face occluder, or a glass/pane sheet closing that face, rejects exposure.
2. Resolve local weather for the glass position/outside cell.
3. Check a narrow lane extending up to three cells outward. Each lane cell tests the cell and the cell above, and compares against the world-surface/precipitation heightmap. This distinguishes a path that is open but still under cover from one that actually reaches sky.
4. Compare sky distance along the candidate face and its opposite face. A side is considered the outside when its sky path is within the search range (up to eight cells) and no farther than the opposite side's path.
5. For rain on top-facing glass, the precipitation heightmap and local weather are checked separately.

The code separately derives a four-bit window-edge mask (top, bottom, left, right) from neighboring glass geometry. Frost and snow patterns use this mask to avoid drawing a full exposed border between connected panes.

A short canopy can leave an open rain lane; a deep solid obstruction stops exposure. This is a geometric/heightmap test, not a simple “solid block within eight blocks above” heuristic.

## 4. Rain simulation

The rain engine is `RainSurface`. It is stateful; it is not regenerated from a time-based random seed every render frame.

### Surface topology
A surface uses four directional panels. Each panel represents a four-block-wide run; the renderer publishes 16 strips (four strips per panel), with each strip four blocks high. This allows state and texture updates to continue across adjacent glass block boundaries. The surface is kept independently of an individual block's rendering call.

### Detail presets
The source defines three different simulation presets:

| Preset | Width | Size weights | Max bead size | Run start/max/stop | Spawn rate | Max drops per panel |
|---|---:|---|---:|---|---:|---:|
| 16px | 16 | 0.62 / 0.38 | 2 | 1 / 2 / 1 | 6 per second | 50 |
| 32px | 32 | 0.45 / 0.35 / 0.15 / 0.05 | 5 | 2 / 4 / 2 | 12 per second | 110 |
| 64px | 64 | 0.30 / 0.28 / 0.22 / 0.12 / 0.06 / 0.02 | 7 | 3 / 6 / 3 | 26 per second | 240 |

The engine uses a fixed 0.05-second simulation step and bounded drop populations. Spawn carry accumulates fractional spawn counts; intensity, amount, exposure and directional wind share influence spawning. It can briefly even out panel populations after a surface is discovered.

### Movement, merging and trails
- Drops are persistent objects with size, location, age, running state, speed/pace, pause countdown, lean and remaining run budget.
- Collision is checked in local spatial buckets rather than all-pairs over the whole panel.
- Merging is based on water volume: size is area-like, combined volume uses the sum of size-squared values, and the resulting size uses the square root. Merges may trigger a run; an existing run can gain speed/budget.
- Running is deliberately irregular. A runner pauses for a random interval, then advances in short bursts. Horizontal lean is refreshed over a randomized interval and incorporates wind; small beads can shed while moving.
- Trails are persistent per-pixel state with per-pixel alpha and color, width approximately tied to bead size, small width jitter, and independent fade timing.
- Drops and trails dry/fade after rain stops; the trail fade duration differs by style.

### Drops and Streaks
These are separate modes, not just different bead sizes. Drops are bead-and-run simulation. Streaks create thin, faster trickles with separate carry, lifetime, length, lateral wind step and terminal bead behavior. Their populations are separately capped.

### Appearance
The renderer builds pixel RGBA surfaces with source-defined bead silhouettes, highlights, body/shadow colors, tapering runner pixels and trail alpha. The supplied texture assets and simulation use the selected 16/32/64 resolution. The actual pixel canvas is uploaded as changing strips rather than rebuilding independent per-block particles.

## 5. Snow, frost, fog and breath

### Snow
`SnowSurface` is a second persistent simulation with eight strips. Snow spawn rate and population cap scale with detail resolution (k = width/32). There are four snowflake shape classes; the shape weights change between detail presets. Flakes land at fixed coordinates and remain stationary. When snowfall stops, each flake has a staggered life and fades/removes independently, on a timescale of tens of seconds. Snow does not reuse rain movement or drip physics.

### Frost
`FrostPattern` generates a pixel field from the four-edge mask. Frost grows inward from only the edges that are actually exposed by the window topology. Its edge reach is wavy/irregular, uses several crystal/ice/dense palettes and occasional sparkles, and is thicker in corners where multiple edges meet. Frost intensity can build while cold/snowy and thaw. There is separate inside frost and configurable rim behavior.

Snow can accumulate as a bottom-edge ledge/pile. The bottom mask and side-edge mask affect its profile; the low-resolution path has a distinct pixel shape, while higher resolutions use a height/noise profile.

### Breath and fog
`BreathFog`, `FogRuns`, `FogCover`, `WipeSway` and related classes implement temporary condensation on the room-facing side of cold glass. Breath patches are localized, irregular/elliptical and can accumulate with successive breaths; they fade after a short period. The feature has first-/third-person wipe behavior and brush interaction. Fog coverage is computed across connected window faces, not just one isolated block. Fog blur is a separate opt-in postprocess, with several strengths and configurable opacity/whiteness; it is disabled by default because of performance cost. The original notes shader compatibility limitations.

## 6. Dust and cleaning

`DustPattern` generates separate normal-sand and red-sand (badlands) textures. It creates edge patina, varied granular pixels, a thicker bottom deposit that builds toward corners and a persistent clean window patch. Dust amount fades over minutes. `DustBrush` maintains connected window groups and per-window/slot state; using the brush against a dusty window can reduce/clean its dust texture and produces a small clear/glint effect. The user can also mark named windows as “no weather”.

## 7. Local weather, seasons and wind

`LocalWeather` resolves weather per glass position from biome precipitation (rain versus snow), biome dryness/red-sand flags and an optional season-provider bridge. It supports Auto and explicit Always Rain / Always Snow / Always Dust preview modes. The implementation caches results by chunk section, notes first/last local weather samples, rechecks a bounded number of sections per tick after a rest interval, and invalidates affected chunk sections when weather changes.

`WindSource` can bridge to Particle Rain and WindLink integrations through optional reflection-based integrations. Wind modifies rain catch/share, runner lean and dust share, rather than just rotating the whole window texture.

## 8. Rendering integration in Java

This is the most important architectural fact in the source. The Java mod intercepts baked block-model rendering/model loading. `GlassModels`, `WeatherGlassModel`, `FilmLayout`, `FilmClip`, `FilmLight`, `FilmSprites` and `SpriteUpload` organize weather films as part of the glass block's own chunk mesh/material pipeline:
- film faces use the exact glass surface geometry and per-face light;
- under/over layers are ordered against the original glass quads;
- texture rectangles are clipped against transparent/custom window geometry;
- surfaces are two-sided where needed with small controlled offsets;
- dynamic sprite pixels are uploaded into the block texture atlas;
- only dirty strips/patterns are uploaded in bounded batches;
- far/inactive surfaces are cached/static rather than simulated continuously.

The effect is therefore not a pile of world-space particles. It is a textured, pixel-art weather film bound to window geometry and integrated into chunk rendering. The Java mod also has depth/visibility handling for interior visibility and optional blurred background rendering.

## 9. Features and settings verified in 0.6.3

The config source includes:
- rain amount Off/Light/Normal/Heavy;
- rain style Drops/Streaks;
- rain detail 16/32/64;
- snow amount/detail;
- inside frost;
- breath and first-/third-person wipe;
- dust amount/detail;
- Auto / Always Rain / Always Snow / Always Dust;
- fog blur Off/Light/Normal/Strong;
- breath/fog opacity and whiteness;
- frost rim styles;
- wind integration;
- modded glass discovery and per-mod/per-block include/exclude choices;
- named “no weather” windows.

## 10. Limitations documented by the original release

The original 0.6.3 description acknowledges specific constraints: some shader packs prevent outside wet effects being seen through a wet window from inside; rain particles from another mod can remain hidden behind stained/tinted glass; dust remains experimental; panes in some four-pane arrangements can glitch; a roof in another chunk section can leave an exposure result stale until mesh rebuild. These are source-version limitations, not claims about the port.

## 11. What this means for the current Bedrock implementation

The current C++ code is a prototype and does not yet port the original architecture:
- It scans a 17×17×9 area (2,601 block positions) on a 120ms refresh path.
- Glass recognition uses block-name suffixes; window shape/transparency is not read from model geometry.
- Exposure relies on local neighbor/roof heuristics rather than the original sky-lane/heightmap and shape-occlusion algorithm.
- Rain is time-seeded and reconstructed on render; merging is temporary pairwise proximity, not persistent water-volume simulation; streaks are a visual variant rather than the original separate trickle system.
- Snowflake placement is deterministic by block and does not reproduce the persistent flake lifecycle.
- Frost/dust are generated patterns, not the full original masks, per-window state and cleaning interaction.
- There is no original seasonal/local weather bridge, modded window geometry/configuration, per-window no-weather state, Particle Rain/WindLink bridge, fog cover/wipe, or blur pipeline.
- It builds a separate world render overlay using tessellator pixel quads; it does not hook into Bedrock glass block mesh building or atlas updates.

This audit is now the source-of-truth checklist for a faithful port. Features must not be marked complete merely because the current implementation has a similarly named setting or approximate visual.
