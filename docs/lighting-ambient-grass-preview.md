# Lighting, ambient life and grass preview

- Nearby lamp light stays visible when you turn away from the lamp.
- Ambient life moves smoothly on long-running computers; its default density is now 1.5.
- Newly loaded grass fills in gradually, including later pieces of the same patch.

Local preview for `F:\AO_SInstall\Anarchy Online`; not a public release. Existing preferences and prepared material caches are preserved.

Fixed, authored lamps are retained separately from moving game lights. The cache holds at most 256 fixtures, drops fixtures beyond 96 metres, and clears on a playfield or instance change. Retained fixtures are submitted only when their light bounds reach the view. Existing frame-light and shadow limits are unchanged; lamp models are not drawn behind the camera to keep their lights alive. Known lamp faults continue to follow their original slow, site-specific timing.

Ambient animation subtracts a device-specific epoch in double precision before sending time to the GPU. At roughly 24 days of system uptime, the old float clock could step in quarter-second jumps. Inactive ambient sprites are rejected before evaluating their two animation paths; their random placement and visible density remain unchanged.

Grass arrival is stored per ground cell in spare bits of the existing 48-byte blade record. Blades arrive over approximately 1.1–1.45 seconds, with a stable stagger. Rebuilding an existing patch retains its old cells' ages. Both shadow passes use the same arrival values, within their existing 128-byte push-constant limit. The 0.6 ms build budget and prepared material cache remain unchanged. The CPU terrain cache adds one 32-bit arrival value per cell.

Validation covers culled and behind-camera lamps, source return, disabling, daylight, instance changes, departure, gradual grass arrival, delayed terrain, distant grass, shadows, ambient clock precision, native settings and previous world-activity/sky fixtures. Controlled rendering checks establish behavior and resource limits; live gameplay still needs a visual check for any remaining distant flicker and frame-time changes.
