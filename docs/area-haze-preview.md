# Playfield-aware distance haze preview

The automatic haze style uses authored climate profiles, with no change to the player's saved strength or custom distances. Ultra selects automatic haze at strength 0.6. The local F: client already uses 0.6, so it picks up the automatic style when reopened.

| Area | Clear foreground | Main transition end | Character |
| --- | ---: | ---: | --- |
| Penumbra | 70 m | 260 m | Pale, cold frost |
| Inferno | 65 m | 245 m | Muted warm ash |
| Forest | 85 m | 300 m | Gentle green air |
| Desert | 105 m | 360 m | Warm mineral dust |
| Coast | 80 m | 290 m | Cool marine air |
| Wetland | 60–65 m | 230–240 m | Denser, low green mist |
| Spirit areas | 75 m | 270 m | Faint lilac |
| Ash areas | 80 m | 280 m | Desaturated grey-violet |
| ICC | 100 m | 350 m | Clearer, neutral city air |

Distances are the start and end of the main smooth ramp, not opaque visibility cutoffs. Farther terrain keeps a readable silhouette. Rain modestly thickens and shortens the transition. Nearby scenery and the high sky remain unchanged.

The renderer analytically integrates a shallow exponential height layer in its existing tone-mapping pass. A small fixed amount of new arithmetic and 32 uniform bytes replace the old distance-only veil; no extra pass, textures, ray marching, geometry or shadows are added. The colour follows the game's current sky and day/night lighting, then receives a restrained climate tint. No time-varying noise is used. Indoor scenes, login screens and unknown playfield identity (0) disable it. Unclassified nonzero playfields use the neutral profile.

F12 Weather controls: **Distance haze strength (0 off)** and **Haze style: Playfield aware / Custom distances**. Custom mode retains the player's original clear/full range settings. The Horizon source catalog has the matching labels and choice; this preview installs only the renderer, not a new public app release.

Local installation uses the preview ownership helper, then verifies the receipt. The previous rock, snow and lava improvements are included. Settings, material packs and prepared caches are preserved. No public release is made by this task.

Validation artifacts are under `build/area-haze-preview`: build log, native profile checks, rendered distance panels across climates and night, strength/custom/disabled comparisons, deterministic-frame comparison, full-HD GPU timing, settings/menu checks, and preview-to-release tests. Installation and its preserved-state fingerprints are recorded separately in `INSTALL.json`.
