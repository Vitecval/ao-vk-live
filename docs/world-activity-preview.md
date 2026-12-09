# World activity preview

Local preview following 0.8.4. No public release or sound overhaul is included.

The new `World activity` switch is in Effects in both settings catalogs. It
defaults on with enhancements; disabling all enhancements disables it. Existing
window activity, ship navigation, weather and shooting-star settings retain their
own controls.

| Requested feature | Implementation |
| --- | --- |
| More working streetlights | 147 typed attachment points across 79 additional lamp models; the existing ICC posts and lounge lamps remain supported. Outdoor, night-only additions use the existing light/shadow budgets. |
| Faulty lamps | About one in nineteen identified lamp sites has a slow brightness dip and recovery, separated by several minutes. |
| Lamp variation | Stable small differences by fixture position; no draw-order randomness or synchronized flickering. |
| Entrance lighting | Five identified entrance models, at roughly 3% of the new street-lamp source strength. |
| Aircraft navigation | Existing attached navigation lights retained. Distant procedural craft use red/green position lights and white strobes. |
| Apartment windows | Already implemented: per-room occupied/dim states with slow fades and independent phases. Retained. |
| Varied traffic | Different route speeds, elevations, directions, gaps and smooth arrival/departure fades. |
| Electrical activity | Small, infrequent sparks on identified broken switches, terminals and fixtures. Geometry plus the original texture identity prevents generic machinery from sparking. |
| Banners | 21 distinct fabric pieces covering 22 model variants; top attachments remain fixed, with shared movement in their shadows. Poles and brackets remain still. |
| Bird flocks | Small nine-bird formations, briefly visible at intervals in fair daytime Rubi-Ka skies. |
| Moths | Tiny non-glowing insects around up to eight nearby lit fixtures after dark; suppressed in substantial rain. |
| Water-edge wildlife | Occasional small surface skimmers on verified shallow water near a bank. The whole movement footprint must remain over water and below the bank. |
| Gradual puddles | Already implemented. Wetness gathers over about 25 seconds and puddles over about 90; both dry more slowly. Retained and tested for frame-rate independence. |
| Lingering drips | Identified pipe outlets and roof edges emit small drops while wet, including after rain stops; known ground limits their fall. |
| Rare shooting stars | The existing system now schedules at most one opportunity per three minutes at the normal frequency, with the original weather/night restrictions. |
| Distant events | An occasional shuttle ascent with a smooth entrance/departure, tied to Rubi-Ka sky traffic. |

The generated fixture catalog contains hashes, texture identities and attachment
coordinates. Original reference geometry and textures remain private under
`build/world-life-preview/references`; they are not distributed. Coverage follows
identified assets rather than guessing from arbitrary bright textures. Additional
unmatched models can be added from captures.

New local activity has a fixed ceiling of 120 sprites, 256 remembered fixture
anchors, eight bank habitats, and a bank search at most once per 1.5 seconds
unless the camera has moved substantially. Existing light and shadow-map limits
are unchanged. Scene changes discard the local anchors and wet-weather history.

Validation: `world_life_check` checks sparse faults, smooth brightness changes,
rain accumulation/drying and catalog invariants. `tests/world_life_render.py`
compares real typed fixture draws, very faint entrance lighting, cloth movement,
wet/dry outlets, sky-only wildlife/events and wet/dry shoreline placement.
Scene-wide coverage and appearance still require a live playtest.

The local preview passed 25 activity renders and 13 existing sky/lighting renders,
plus native settings, lamp/weather policy and 2,010 ship-environment checks. The
installed F: renderer matches the tested checksum; 14,426 prepared material files,
bindings and saved preferences were preserved. Shader preparation appended to the
existing local cache. No public version was published by this preview task.
