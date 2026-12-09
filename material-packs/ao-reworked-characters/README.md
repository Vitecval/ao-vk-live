# Reworked character and equipment artwork

This pack is private staging. Do not publish, upload, or include it in a public
source snapshot until the user explicitly approves the finished package.

The Standard Enhanced library remains the default. Reworked surfaces are selected
with Character & equipment materials enabled and Artwork set to Reworked.
Surfaces not yet reworked fall back to Standard Enhanced.

`manifest.json` records generated surfaces and SHA-256 hashes of the runtime maps.
`source-art` keeps the new full-resolution paintings; `maps` contains the runtime
albedo, detail normal, occlusion/roughness/metalness and emission maps.
`prompts.json` stores the exact prompts used with the built-in image generation
tool. `worklist.json` records discovery scope, progress, deadline and stop rules.
Original game image references are private working inputs under build/ and are
not part of this pack.

Each completed atlas has been visually reviewed. That review does not establish
fit on every live game mesh: the worklist explicitly records live fit as pending.
Original alpha is retained by the renderer. Existing reviewed material zoning is
retained so fabrics, metal and organic skin keep appropriate material response.
No new emission is inferred from the generated painting.

Authoring references can export the native RGB color channels independently of
AO's alpha channel. This avoids hiding albedo regions when source alpha contains
material data. The original game alpha remains a separate runtime input; no new
opacity mask is inferred from the painting. Reference exports stay under build/.
