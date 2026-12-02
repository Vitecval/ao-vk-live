# Horizon 0.8.2 option presentation

Settings retain their original keys, ranges and numeric storage. Presentation
uses category and parent overrides, so old INIs and named presets remain readable.
Mode dropdowns provide names; legacy fractional values appear as Custom until
the player explicitly selects a replacement. Choosing a terrain mode also clears
the hidden Enhanced Ground override, so that the selected mode can take effect.

SharedGround+ remains visible under Terrain rendering. Its children include
pebbles, rocks and scree, fine grain, surface roughness, HD ground textures,
cliff edge softness, projection and rock details, tile repetition reduction,
colour variation, distant terrain detail, snow powder and snow footprints.

The audit follows `DrawNativeGround` / `DrawNativeClutter` / `DrawNativePebbles`,
the shared terrain material path and snow shaders. SharedGround+ retains AO's
submitted terrain, so legacy replacement-patch tessellation and cliff displacement
controls are hidden. Its forced-off terrain AO, sun relighting, dune lighting,
sand ripple/depth/glint/footprint and ground blending controls are also hidden,
along with legacy replacement-ground range and far texture-resolution controls.
The original options remain in the renderer and saved data for compatibility.

The old SharedGround+ effective pebble value was always 0.15. It now scales by
the saved amount: zero disables pebbles, one keeps that sparse density, and two
doubles it. The Enhanced Ground path retains its original density semantics.
Ultra already uses one and therefore retains its existing appearance.

`preview23_settings_check --shared-ground-082` loads the actual isolated addon
and verifies effective density, saved values and terrain/master transitions.
Horizon UI checks exercise named dropdowns, legacy-value preservation, option
visibility, nested groups, search, version cards and selected-client saving.
