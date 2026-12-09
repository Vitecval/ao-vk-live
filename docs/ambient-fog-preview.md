# Atmospheric fog follow-up

The first local preview added distance haze. This follow-up improves the existing fog itself: a continuous ground-relative layer, with broad slowly drifting banks and authored climate, daylight and weather responses.

- Clear foreground: 16–30 metres depending on the area, with a soft onset beyond that.
- Dawn: stronger banks and mist, warming slightly as sunlight reaches them.
- Day: generally clearer; Penumbra retains cold suspended frost and Inferno retains dry warm smoke.
- Night: cool moonlit fog, restrained in cities, with readable silhouettes and an unchanged upper sky.
- Weather: rain thickens/deepens the layer; recent rain lingers and dries gradually. Inferno strongly suppresses the wet-mist response.
- Height: valleys retain fog; higher views clear above the layer. The floor is measured from the current playfield, never carried from the departed one.

Lost Eden was inspected read-only at the user's request. Its local tweak JSON uses sky-coloured height fog, regional overrides, and different weather limits: Penumbra sets meanFreePath to 500 versus 2000 in the default outdoor profiles, and Inferno suppresses wet mist. These are design references. No Lost Eden artwork, shaders, assemblies or database assets are copied or modified. The inspected values are recorded in build/ambient-fog-preview/LOST-EDEN-REFERENCE.json.

Horizon implements its own analytic exponential height integral and two fixed world-space bank cover samples in the existing tone-mapping pass, replacing its older ten-step valley-bank march in automatic mode. Noise is continuous in world space and carried by accumulated wind; it does not use frame jitter or screen coordinates. There are no new passes, textures, geometry or lighting allocations. Existing rain/sandstorm lighting remains intact. Manual fog styles retain precedence, and custom-distance mode retains the original fog path.

Controls in Ctrl+Shift+F12, Weather: **Atmospheric fog and haze**, **Fog density (area, time and weather)**, **Drifting fog banks**, and **Atmosphere style: Playfield aware / Custom distances**. Existing strength preferences are preserved. The matching Horizon source catalog is updated; the local preview installs the renderer only.

Validation: native profile tests cover climate differences, weather, dawn/night, finite values and continuity through 2001 daylight samples per climate. Render comparisons cover foreground preservation, density and bank controls, higher camera positions, camera movement, fixed-time repeatability, manual precedence, unknown zones, night/day/rain, and Vulkan validation. Rain's older volume pass can vary by a few isolated output levels between runs, so its foreground comparison allows a mean difference of at most 0.05/255; dry comparisons must match exactly. Full-HD timing and test results are stored separately under build/ambient-fog-preview.

Install through tools/register-local-preview.ps1 -Install, then -VerifyOnly. Preserve settings, prepared caches, mesh identifiers and material packs. This is a local test, not a public release.
