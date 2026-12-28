# Cinematic Interactions — Bedrock / LeviLauncher port

## Target
- Minecraft Bedrock 1.26.x (same manifest family as the current LeviLauncher project)
- LeviLauncher Android 1.7.8
- Android ARM64 (arm64-v8a)
- Native Preloader mod, packaged as .levipack

## Source reference
- Original: https://github.com/neoldev/CinematicInteractions
- Original code license: MIT; preserve the copyright and license notice in redistributed source.
- Third-party Just a Hammer model: CC BY 4.0; keep its attribution and adaptation notice if that model is reused.
- This port is a native Bedrock implementation. Java/Fabric/NeoForge classes cannot be loaded by Bedrock.

## Feature inventory to port
1. Station entry/exit: detect supported workstation interaction, validate reach and clearance, move camera smoothly into a station-specific pose, and restore normal control on exit/death/dimension change/block removal.
2. First-person arms: render the player's skin-textured arms with station-specific animation tracks and held props.
3. Crafting table: visible 3x3 tabletop slots, place/take/drag/spread items, recipe matching, ingredient preview, lay-out from inventory, craft once/craft all, persistent block state, and multiplayer synchronization.
4. Smelting: furnace, smoker, blast furnace and crafter scenes with hand loading/unloading, fuel/input/output presentation, and progress state.
5. Tool stations: anvil hammering, grindstone, smithing table and stonecutter interactions.
6. Enchanting/brewing: item placement, lapis/bottle handling, animated runes/effects, and synchronized station state.
7. Loom/cartography: visible materials, map/banner work surfaces, and station-specific actions.
8. Books/music: lectern page turns, chiseled bookshelf book handling, jukebox disc insertion/ejection.
9. Campfires/beacons: sitting/leaning scenes, cooking progress, and beacon presentation.
10. Nearby-station transitions, quick return, optional third-person orbit, configurable cinematic bars/hints/camera lean/zoom/speed/shake/flashes.
11. Safe fallback to vanilla interaction when a station is unsupported, obstructed, out of reach, or the scene cannot initialize.

## Porting constraints
- Keep gameplay authority in Bedrock's server/world state; visual overlays must never create, duplicate, or consume inventory items on their own.
- Prefer stable Preloader public APIs. Any version-specific Bedrock hooks must be guarded by verified signatures and fail closed when unresolved.
- Avoid hard-coded object offsets unless they are version-gated and validated; no dereference of unverified pointers.
- Use bounded session/item/render caches and release all state on unload, disconnect, dimension change, player death, or block removal.
- No claim of feature completion from a successful compile alone.

## Validation gates
- Build and package for arm64-v8a.
- Inspect manifest, archive integrity, ELF architecture, and dynamic dependencies.
- Test station entry/exit, camera restore, hand visibility, each supported station, inventory correctness, multiplayer sync, low-FPS behavior, and crash/reload lifecycle on an actual LeviLauncher device.
- Mark every device-only test NOT TESTED until evidence exists.

## Current status
- Original repository and feature surface identified.
- Native target/build baseline identified from the user's LeviLauncher project.
- Implementation and gameplay verification are not complete.