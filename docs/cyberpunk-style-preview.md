# Cyberpunk visual style preview

In-game: Ctrl+Shift+F12 → General → Visual style → Cyberpunk. Style strength
sits beneath it. The default is Horizon; switching back restores the player's
individual effect preferences rather than overwriting them with a preset.

The style coordinates the existing HDR/material lighting, practical lamps,
window activity, restrained bloom, coloured-light retention, bounce light,
reflections and playfield-aware atmosphere. It uses the installed HD library.
It changes no geometry budgets, shadow-map counts, render scale, weather
selection, clock, artwork selections or sound preferences.

A small analytic world-only grade favours cool neutral shadows and warm
practical lights while protecting saturated sources and material midtones.
Its weight is strongest in cities and gentler in wilderness, Penumbra and
Inferno. It uses a reserved component of the existing post-process parameter
block; there is no additional full-screen pass or texture lookup for the grade.

Wet-surface reflection strength follows existing rain/recent-wetness state.
Cities retain a polished finish with stronger reflections after rain; dry wilderness does not. Snow,
volcanic terrain and interiors do not receive that damp-floor treatment. The
previously disabled animated wet-ground/probe path remains disabled.

The native settings overlay applies effective values only. Saved individual
settings remain intact, quality presets retain the visual style, the graphics
master disables it, and zero strength reproduces the original look exactly.
The companion catalogue preserves the native visibility of obsolete and
compatibility controls while carrying complete metadata for presets.

Validation: native saved/effective-setting cycle, profile/region policy,
city day/night and Penumbra/Inferno renders, exact zero-strength image equality,
six UI/weather/exposure cases, graphics validation, companion self-tests and
the preview-to-public-update tests. The simple 1280×720 panel fixture measured
0.47 ms baseline and 0.76–0.79 ms with the coordinated effects; this is a small
controlled scene, not a live-client FPS prediction. The colour grade itself
shares the existing tone pass. Local preview installation uses the ownership
helper and preserves settings, prepared caches and downloaded packs.

## Lighting preview 2

Cyberpunk now changes source lighting and materials before tone mapping. HDR
world surfaces replace broad legacy ambient fill with a cooler, directional
sky/bounce balance. The sun is warmer, while other directional fill remains
cooler. SharedGround+ lightmaps separately preserve sky and shadowed key energy.
Interface, sky and unlit labels do not use this lighting path.

Manufactured metal, glazing and city paving have a stronger roughness/reflection
response, retaining normal detail and specular antialiasing. Concrete remains a
dielectric. Mineral/temple/ice, character and foliage surfaces are excluded from
polishing. Horizon and zero style strength retain the original response.

Reviewed ICC holographic signs gain coloured self-light and front-facing local
spill. White-backed profession posters keep their bounded readable face. Spill
uses the existing light grid and 64-light limit, with at most 12 nearby sign
emitters and 48 remembered fixtures. It never takes an additional shadow cube;
there is no new geometry, texture atlas, fullscreen pass or ray-march. These
unshadowed local emitters are a bounded approximation, not path-traced lighting.

Validated build: 97ac3d373769c844aca2c79f88a1a408180980563fb377b845954addc2c5b6ec.
Evidence: build/cyberpunk-lighting-preview/lighting-checks/RESULTS.json and
ui-checks/RESULTS.json. Ten native lighting/material cases verify zero-strength
pixel identity, real direct-light spill, a 24-sign stress scene reaching the
12-light cap, smoother manufactured materials and retained matte mineral
surfaces. Six UI cases preserve exact atlas/pointer RGB values. Regional render
checks, native saved/effective settings and ten preview/update checks pass.

On the RTX 2070 SUPER the controlled 1280x720 city material fixture measured
3.05 ms for Horizon, 3.58 ms with Cyberpunk and one sign, and 4.72 ms for the
24-sign stress scene (12 emitters). These synthetic scenes do not predict live
city FPS. Live screenshots/performance feedback are still required to assess the
finished look across playfields. This is a local preview, not a public release.

## City preview 3

Local candidate SHA256: 59ef9d23d3103fa96854f88b77a3a9cb93b31089b1c50af3d345a9e7f8c3000d.

The visible reflection masks and PBR specular response are reduced to 80% of
preview 2, with ground/up-facing non-character surfaces at 60% (absolute, not
0.8 times 0.6). Above-water reflection is also reduced by 20%. Material normals,
roughness variation and antialiasing are retained.

Urban lighting has a broader overhead sky/facade fill, independent of the sun's
azimuth, with less key-light dominance on terrain. Sun/shadow direction remains
coherent. ICC/Trade city classification is explicit; city haze begins closer and
uses a little more lit local atmosphere, with day/night and weather response.
Natural Shadowlands palettes are unchanged by the city-only haze override.

An optional world-space sign pass supplies original Rubi-Ka labels in four source
colours. Reviewed sign faces receive companion blade signs; sufficiently broad,
planar static metal/painted facades may receive upper-wall panels. Curved pieces,
floors, characters, foliage, indoors and login/UI scenes are rejected. Housing,
lettering, borders and screen detail are procedural; no third-party sign artwork
or new texture pack is copied. Glyph strokes are joined and antialiased.

Panels use real scene depth and world-space motion vectors, before bloom and UI.
They retain up to 96 nearby anchors across camera turns, clear on zone change,
render at most 32 panels in one bounded draw, and fade only at 130-180m range.
Matching practical sources share the existing twelve-sign-source/64-frame-light
budget; no extra shadow cubes. No city environment geometry or collision is
replaced. This does not reproduce Night City's architecture or path tracing.

SharedGround+ full-HD detail now includes the asphalt transition branch, which
previously retained different fine grain from neighbouring gravel. Independent
natural repaints no longer claim the manufactured-layout exemption in the HD
path. Native alpha/indices, road shape, cutouts, manufactured paving and snow/ice
rules remain in force. The latest retail scan rvk-frame-214104 (zone 710) showed
18/19/180-family terrain with complete geometry and visibly inconsistent grain;
final in-game confirmation of that patch is still required.

Validation: ten native lighting/material/sign cases; six UI/weather/cached-frame
cases; six regional/off/zero-strength cases; two road/gravel/paving ground cases;
actual saved/effective settings cycle; city-region policy; ten preview-to-release
update checks. The ground fixture keeps identical indices with zero hidden cells,
HD natural transitions and preserved manufactured tile 20. Evidence lives under
build/cyberpunk-city-preview/*-checks/RESULTS.json. Synthetic GPU timings are in
lighting-checks/RESULTS.json; they do not predict live client FPS.

Installation is private on F: through register-local-preview.ps1 -Install and
-VerifyOnly with an independent frozen source. It preserves personal settings,
prepared caches, mesh IDs and existing pack files. No public release is published.

## Existing signs and practical-light corrections, 2026-12-09

This supersedes the added city-sign panels above: their shaders, geometry,
pipeline and generated light sources have been removed. Only reviewed existing
signs receive Cyberpunk styling and bounded front-facing spill. Horizon does not
receive that styling. Existing additive sign 1010004:200348 now retains a visible
source and bloom in both looks, including its native vertex-emissive/alpha path.

Horizon can show practical lamp beams through its volumetric-light setting,
independently of source halos or Cyberpunk. Clear-weather air no longer prevents
those local beams. Tiny floor sources, below-ground point sources and oversized
studio fill do not scatter into the air; their surface light remains. Scattering
uses three fixed samples, a lower overlap ceiling and a soft screen-edge
visibility transition. No additional shadow cubes or unbounded ray march.

Cyberpunk no longer applies wetness/paving polish to arbitrary object floors such
as carpet. Authored room lighting receives no regional Cyberpunk colour weight,
and the identified warm lounge lamps keep the saved Horizon point-light intensity
even when their building belongs to an outdoor playfield. Carried lights retain
their independent scale. Settings are not rewritten.

Frame-light state is reset at scene start; post effects use the captured world
camera rather than a subsequently changed interface/preview camera. The retail
scans 000520/524 and 000704/706/724 include both preview and world-camera data;
they motivate this guard but do not by themselves prove the exact glare cause.

Validated DLL SHA256:
`9b8eb389797421f1fc7e88cf8068052114b754807e2a871474e3662fb003ccee`.
Evidence: build/city-lighting-fixes-preview, fourteen targeted sign/air/camera/real
lamp renders, ten lighting/material cases, six interface cases, six regional
cases and two terrain cases (38 total), saved/effective settings tests, policy
checks and all ten preview-to-public-update checks. The real lamp has visible
Horizon beams; floor-source air off/on and stale-view world output are exact
matches. The original retail viewing angles and lounge balance still need live
confirmation after reopening the F: client. This remains a local preview.
