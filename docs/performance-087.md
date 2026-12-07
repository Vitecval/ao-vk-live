# 0.8.7 performance and update fixes

The installed, player-tested renderer is shipped unchanged. Rock generation runs
as bounded background jobs; connected meshes retain their authored joins and
remain cached on camera return. Cache admission reclaims old-zone shapes and
retries deferred geometry instead of leaving permanent fallback surfaces.
Grass capture and raised cover resume within separate per-frame work budgets.
Visible materials take priority over offscreen decode and upload requests;
shared uploaded maps no longer consume the staging allowance twice.
Background focus changes retain reusable presentation resources.

Horizon can retry its pinned bundled graphics without another GitHub request.
Local previews record file ownership so later public updates remain supported.
Settings, artwork, prepared materials, and shader caches are preserved.
The unfinished sound overhaul and raised bark experiment are excluded.
