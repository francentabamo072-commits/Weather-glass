# Weather Glass — Validation Matrix

**Target:** LeviLauncher Android 1.7.8, ARM64 (arm64-v8a)  
**Current validation state:** NOT TESTED on an Android device. A successful CI build is not gameplay validation.

| Test | Expected behavior | Actual result | Status | Evidence / notes |
|---|---|---|---|---|
| Newly placed glass | Surface is discovered and effects appear only on exposed face | Not observed | NOT TESTED | Requires in-game capture |
| Newly placed glass pane | Correct pane plane/orientation; no floating or missing effect | Not observed | NOT TESTED | Test isolated pane and junctions |
| Connected glass window | Effects continue smoothly across block seams | Not observed | NOT TESTED | Track one drop across horizontal and vertical seams |
| Large glass wall | Bounded CPU/GPU cost; no missing tiles | Not observed | NOT TESTED | Measure frame time and memory |
| Rain outside a house | Rain appears on weather-facing exterior glass | Not observed | NOT TESTED | Record exterior and interior views |
| Rain while standing inside | Exterior rain remains visible through window; no interior rain layer | Not observed | NOT TESTED | Check both camera sides |
| Short canopy | One- or two-block canopy follows reference exposure behavior | Not observed | NOT TESTED | Compare with open window |
| Deep roof / porch | Deeply sheltered glass remains dry | Not observed | NOT TESTED | Test several overhang depths |
| Snow accumulation | Snowflakes stay fixed; bottom buildup persists and fades correctly | Not observed | NOT TESTED | Capture start, active snow, and post-snow |
| Stationary frost | Edge frost thickens toward corners; no drifting | Not observed | NOT TESTED | Include day/night and thaw |
| Dust and sand | Dry-storm deposits appear; badlands deposits are red | Not observed | NOT TESTED | Include fade after storm |
| Breaking/replacing glass | Old surface state disappears; replacement is rediscovered | Not observed | NOT TESTED | Watch for orphaned quads |
| Changing weather | Rain/snow/dust states transition and fade without stale overlays | Not observed | NOT TESTED | Cycle clear/rain/snow/thunder |
| Leaving/re-entering world | Hooks and caches reset safely; no stale world pointers | Not observed | NOT TESTED | Repeat several world transitions |
| Different camera angles | Correct depth, transparency, and face orientation | Not observed | NOT TESTED | Test inside/outside and oblique angles |
| Performance with large windows | Stable frame time, bounded memory, no render-thread stalls | Not observed | NOT TESTED | Record device model, FPS, and memory |

## Release gate

Do not mark this matrix as passed from compilation alone. Every test needs an actual Android gameplay observation and evidence (screenshot, video, log, or measured metric). Any unavailable test remains NOT TESTED and must be listed as a release limitation.
