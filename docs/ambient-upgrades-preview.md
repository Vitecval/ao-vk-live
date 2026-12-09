# LE-inspired ambience preview

This local renderer preview includes the playfield-aware fog follow-up and five approved improvements inspired by the read-only review of Lost Eden's local tweak settings. No LE artwork, code or database content is installed.

- **Atmosphere:** authored fog for each climate, continuous dawn/night/weather response, ground-relative layers and wind-driven banks. Night fog keeps a visible cool colour. The nearby scene stays clear.
- **Fog-lit lamps:** existing static point/spot lights scatter their own colour into nearby mist. Character-carried lights are excluded. Spot cones, distance fade and a conservative emitter-depth check limit light through walls. The shader considers the existing 64-light list, bounds each volume to 14 m, fades lamps between 40–60 m from the camera, and caps overlapping contributions at six per ray. No new lights, geometry, passes or shadow maps are allocated.
- **Window variety:** existing shared rooms receive stable decorative palettes, a broader spread of blind openings, gradual warmth changes and mixed 4/8/17/34-minute light cycles. The static-light preference stops the new timed changes. Geometry, aperture bounds, room addressing and material safety guards are unchanged.
- **Dawn/dusk brightness:** a continuous, modest exposure curve in Soft skies reduces the sunrise brightness surge and gives deep night a small lift. It multiplies the player's exposure preference and never grades the UI. Original/custom atmosphere styles retain their former exposure path.
- **Moon shading:** the visible primary moon is lit from the actual sun direction, with a dim unlit face. Moonlight follows the illuminated fraction while keeping a minimum for gameplay visibility. Rubi-Ka's original red artwork and native sky direction are retained.
- **Holographic signs:** reviewed classic ICC direction panels and shop atlases receive anti-aliased fine lines and a slow light sweep. Original glyphs, UVs and alpha stay unchanged. Brightness remains bounded; white profession posters and Grid destination labels are excluded from this treatment.

Controls use existing preferences: Weather's atmospheric fog/density/banks and Playfield-aware style, Soft skies, Window activity, and World activity with Light source glow for lamp fog. The default Ultra settings enable these. The local F: preferences are retained rather than replaced by preset defaults.

Validation is in build/ambient-upgrades-preview: profile/unit checks, climate/weather/height/movement comparisons, sign readability and untouched-poster controls, settled-clock window activity controls, moon-phase comparisons, existing moon-shadow/streetlight regressions and Vulkan validation. Lamp timing includes a deliberately crowded 64-light case; it is a controlled benchmark, not a live FPS guarantee. Test fixture setup and camera alignment were corrected where the initial checks did not represent actual game materials or the visible moon.

Installation uses the preview ownership helper and post-install verification. Settings, packs, mesh identifiers, prepared material caches and shaders are preserved. Nothing is published by this task.
