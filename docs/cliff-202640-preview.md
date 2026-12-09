# Single cliff wall preview

Local preview for **1010004:202640**, `shadowlandrock_layered_2.png`.

- Sculpted rock layers and recessed cracks.
- Thin, closed stone slabs projecting from the wall.
- Dry, matte rock using the original colours and matching geometric shadows.

Enabled with **Materials → Enhanced Rocks**. Setting that control to zero restores the original wall. Other texture identities remain unchanged. Original AO collision is retained.

The private pack covers 28 distinct matching mesh pieces across 31 original model variants. Those variants share this one texture; this does not enable a general rock overhaul. Retail reference images and archives stay in the workspace. Only derived preview geometry is installed locally, with no public release.

Each template is built once, with physical relief guided by the original layered artwork and a continuous geological field. A mesh-wide border-distance field pins open joins and texture seams; topology checks reject new open edges. The surface relief stays below 0.6 local game units. Up to 18 thin, closed ledges are added per piece; very small border pieces omit them. Vertex lighting is interpolated from the original vertices.

The renderer validates the exact source geometry and vertex count before using a template. It caches at most 32 MiB / 128 templates, with a 40,000-triangle ceiling per template. Detailed geometry is full within 80 metres of the source bounds, blends to the original over 80–120 metres, and uses the original beyond that. Both scene and shadow passes consume the same fixed geometry and fade masks. Replaced shadow variants are retired when changing detail or switching the feature off/on. Existing light and shadow budgets are unchanged.

Validation includes all template hashes and geometry bounds, preserved joins, actual retail wall rendering, unrelated textures, distant fallback, distance transition, live off/on restoration, malformed-pack fallback, native Vulkan checks, and the preceding lamp/grass regressions. Controlled fixture timings are recorded with the renders; live gameplay performance and artistic approval remain for the user's F: playtest.
