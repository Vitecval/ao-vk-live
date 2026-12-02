# Distant grass in 0.8.1

`RVK_GrassFar` adds an optional sparse outer field beyond `RVK_GrassDist`.
Ultra enables it; Modern and existing INIs retain their previous range unless
the player chooses Ultra or switches Distant grass on in Plants. A fresh
installation starts in Ultra. Graphics updates preserve saved preferences.

The outer radius is the near radius plus 80 m, capped at 160 m. With Ultra's
80 m near radius, the outer field reaches 160 m. It uses one sixteenth of the
blade records and the existing simpler index pattern. Dense blades retain
their original per-blade fade distances; sparse blades stay visible farther
out and smoothly shrink away over the outer 35% of the extended radius.
Sparse blades widen as dense blades disappear. Their positions and hashes
are identical in sparse and full tile builds, so promotion adds detail
without moving the outer field's blades.

Full tile detail is prepared 16 m before dense blades can become visible.
Departure has another 16 m of hysteresis to avoid rebuilding repeatedly
when turning around. Far builds skip fifteen sixteenths of candidate hashes
before ground sampling, clump evaluation, blade construction and upload.
Builds retain the existing per-frame time budget and nearest-first order.
The ground coverage filter, roads, cover rejection and lighting remain in
use; this does not put grass on every surface or invent uncaptured terrain.
Native terrain must have been submitted by the client to seed the field.

Grass shadow coverage stays at the original near radius. Persistent texture,
material and shader caches are unchanged. The additional ground tiles and
visible sparse blades have a cost; this setting is optional.

`tests/distant_grass_render.py` renders equal static terrain with the setting
off/on and exercises camera movement plus repeated live changes under Vulkan
synchronization validation. It checks actual outer grass draw submissions,
sparse tile storage, image coverage differences and validation output.
These are controlled fixtures, not retail captures of the player's forest.
