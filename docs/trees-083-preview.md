# Trees and water in 0.8.3

Previewed in `F:\AO_SInstall\Anarchy Online` before release.
Sound overhaul additions remain excluded. Personal settings, original client
files and all 14,345 existing prepared texture caches are retained. No new
backups were created, as requested.

## Trees � expanded full library

The complete installed inventory contains 261 tree/variant models. All 259 with
original 3D wood now use enhanced trunks: 397 exact wood geometry identities and
267 canopy identities. The other two resources are half-unit billboard-only bush
clusters; their foliage is upgraded and there is no original 3D trunk to replace.
Fifty obsolete name-only resources absent from the client database and 32
non-tree props (helmets, signs, altars, etc.) are audited separately.

Each generic wood detail level retains every original wood vertex, including
its roots. Curved surface subdivisions round the old angular surfaces, and 83
models gain additional branches contained by their existing canopy bounds.
Shared wood pieces must fit all their consuming models. Original material UVs
remain; per-instance vertex lighting colours transfer from the source vertices.
The approved oak retains its authored extended trunk and broad measured roots.
All near/mid/far levels remain enhanced. Smooth tree transitions blends adjacent
levels across 28–42 and 74–106 units, with a short time blend for rapid movement.
Complementary per-pixel masks apply to colour, depth and shadows. The setting is
visible under Plants and defaults On, including Ultra. Switching it Off retains
the old 35/90 distance thresholds.

Distant enhanced trees defaults On under Plants in both interfaces. Known tree
crowns use fewer larger sprigs throughout the loaded world, rather than stopping
at the old near-detail distance and restoring full original canopy sheets. Scene,
depth and shadow draws use the same detail policy. Unknown props retain the
conservative existing foliage classification. Unusual leaf artwork and palm
frond silhouettes are preserved. The tree checkbox and master switch restore
the original geometry; a corrupt/missing asset safely retains the original mesh.

The CPU mesh-template cache is bounded to approximately 32 MiB plus the current
incoming template. Instances reuse these templates. Prepared texture caches are
independent and retained. This iteration adds geometry, rather than replacing
the existing texture pack or decoding those textures again.

The 41 authored vegetation textures now accompany 321 covered vegetation models
when the complete trunk library is included. Source references remain under
build/; only new artwork and generated runtime meshes are installed.

## Toggle recovery and water

F: captures `rvk-frame-000909` (swimming) and `rvk-frame-001231` (after toggling)
were inspected. The latter lost enhanced maps on 52 shared texture identities.
Master off/on unnecessarily changed pack selection and refreshed 1,290 identities.
Pack selection now stays resident while effective drawing controls restore
Original appearance. Deliberate style changes still refresh their artwork.

A trailing separator in the material worker's cache path derived the wrong
client root for prepared bindings. Resolving the parent components lexically
fixes that lookup. Existing cache data remains compatible. The release adds 81
prepared recipes, sharing 50 byte-identical pixel payloads (126 MiB). The original
catalogue and companion downloads remain unchanged. Setup adds the tree catalogue
and binds both to the installed paths and timestamps. Relocated native and
256-pixel checks match fresh decoding under both alpha policies for all 81 recipes.

Enhanced water now waits for the scene geometry, so characters submitted after
AO's water mesh enter the refraction source before water writes depth. The queue
retains source texture and rendering state, and releases references on incomplete
frames and teardown. SharedGround+ permits modern ripple simulation. Only the
specific `GfxVisualWaterRing` effect is suppressed when modern swimming ripples
are available; other trails retain their rendering.

## Options and app

Both interfaces present Sunlight with Original and Enhanced Daylight (happier).
Saved custom clock modes remain valid. Enhanced Ground Renderer, ICC Tiles and
unused controls stay hidden. Used SG+ controls are grouped and named, including
snow smoothing and relief used by Penumbra's native patches. A successfully sent
suggestion clears its form and visibly disables repeated sending.

The app and renderer ship together as 0.8.3. Existing installations retain their
saved preferences; new installations start with Ultra. The sound workshop is
excluded, and the previously published ambience is unchanged.

## Verification

- 60 real app UI checks, including Sunlight and suggestion success/retry.
- Native defaults, hidden controls, grouping, SG+ switching, saved preferences
  and legacy sunlight restart.
- Repeated master toggles restore identical enhanced pixels. Original mode
  changes 123,200 fixture pixels; tested master toggles cause no pack refresh.
- Existing and new F: cache probes match fresh native/256-pixel decoding, with
  and without a trailing separator. Corrupt/truncated cache and source/quality
  invalidation checks run only in scratch files.
- Positive foliage draw count; identical Full HD alpha compatibility renders;
  identical immediate/delayed atlas output after arrival.
- Static swimmer before/after water gives identical output. SG+ swimming wakes
  affect 6,875 fixture pixels when enabled.
- Material upload failure cleanup and enhancements-off login checks pass.
- 54 authored asset checks cover indices, normals, root footprint at each detail
  level, triangle budgets, embedded textures and rendered output.
- 9,528 full-library checks cover every generated mesh, all detail levels,
  colour references, original root positions and complete source inventory.
- Tree off/on restores identical enhanced pixels (278,950 changed when off).
- At 200 units, 368 enhanced sprigs remain visible with an enhanced LOD 2 trunk;
  the legacy distance policy draws zero. Distant images differ in 312 pixels.
- A 64-tree mixed scene renders 180 frames in 2.698 seconds total in the fixture;
  this includes startup and screenshot work and is not a retail FPS promise.
- Corrupt-asset output exactly matches a deliberate original-trunk fallback.
- Installed renderer/app/asset hashes and all 14,426 prepared files verified.
  All 81 existing preview texture recipes were reused; no cache files rebuilt.

The user approved the expanded tree preview. Controlled render checks additionally
verify crossfades at both boundaries, a moving-camera sweep with sun shadows, and
identical pixels with depth equality enabled and disabled. The reported thin
mcclean trunk (bark 1010004:6254) retains its original narrow taper: smoothing
displacement is bounded by local triangle width, and added branches anchor to
the trunk surface at their actual height. These checks are not retail FPS claims.

Authoring: `tools/tree-pilot-083.py`, `tools/render-tree-pilot-083.py`.
Inventory/package: `tools/forest-preview-083.py`; full wood library authoring:
`tools/tree-library-083.py`.
Guarded local installation: `tools/install-horizon083-preview.ps1`.
Installed hashes: `build/horizon-083/INSTALL.json` and client
`randy-vk/preview-083.json`. Original extracted references stay under build/;
only new artwork and authored wood geometry are installed.
