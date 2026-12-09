# Ground lighting stability preview, 2026-12-09

Retail evidence: F: captures 032613/032616 (Omni city, playfield 705),
032833/032902 (Omni-Trade, playfield 710). The polygonal brightness pattern is
present in the linear scene but absent from the material/albedo target. It is
therefore upstream of fog, bloom and display grading.

## Terrain lightmap coordinates

SharedGround+ keeps AO's submitted geometry and chunk-local lightmaps. The old
shader treated every surface with a native material table as generated terrain,
and resampled its lightmap from world position / cell size / bound image size.
That is valid for generated meshes using the playfield-wide lightmap; it is
wrong for AO's smaller 32x32 chunk atlases, their UV origins and clamped samplers.
Retail fit records explicitly show local origins such as -3/-2.

Original submitted terrain now retains its already sampled lightmap and UVs.
Generated rocks, pebbles and native terrain keep the global sampling path.
No texture recolouring, ground coverage replacement, source-alpha removal or
blur is used to conceal the mismatch.

The new native test binds equivalent lighting as either four local clamped
atlases or a full playfield image at identical physical texel density. Rebuilding
with the previous equation fails with mean RGB error 10.495972; the corrected
equation gives exactly 0.0. Evidence: before-stability.log, BEFORE.json and
stability-checks/RESULTS.json under build/ground-lighting-fix-preview.

## View-culled city area fill

The first pair of captures moves only about four metres but adds/removes a
250m-range fill at (440.19, 50, 580.73). These lights are collected from the
game's visible submissions, so the previous-frame list alone is not a stable
set of world light sources.

Remember only the reviewed Omni city fill signature: point light, range 250,
attenuation 1.33 or 2.0 / .0004 / .00158. The renderer keeps at most 64, updates
their authored colour when resubmitted, removes distant entries and clears the
set at every playfield/generation change. Newly discovered sources ease in over
30 frames. Ordinary game, combat, carried and arbitrary moving lights retain
their original lifetimes. No new source geometry or shadow-map allocation.

The GPU test verifies identical completed lighting with a source continuously
submitted versus omitted after being seen; its measurable ground contribution
is 1.094109 RGB levels in the fixture. An ordinary omitted light still switches
off, and a playfield change clears the remembered fill exactly.

This preview also reruns the previous sign, lamp-beam, glare, interface, region,
ground coverage and update-path checks. All installation is private through the
ownership-aware preview helper; personal settings, material/shader caches and
downloaded artwork are preserved. Retail confirmation of the photographed
locations remains a player test, not something synthetic fixtures can establish.

Installed private build: ground-lighting-fix-preview-5, renderer SHA256
`fe1cd99fc4887e526eaead52f77ee6120eaca4a8afd4ec29d8c80ac8a111d9d3`.
All 46 native render cases, saved/effective settings and ten update-path cases
passed. Install/VerifyOnly receipts are in the preview directory; all 14,429
prepared cache files, settings and mesh identities were preserved.
