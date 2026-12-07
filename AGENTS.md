# Local game previews

When installing local renderer or artwork previews, preserve the player's ability
to update afterward through Horizon. Use `tools/register-local-preview.ps1 -Install`
with a descriptor containing `format: 1`, a version, and explicit `files` entries
with `path`, independent workspace `source`, and the verified `sha256`.

Do not copy a renderer or public installer asset directly into the game folder
without updating its ownership record. The helper commits files and their receipt
together and carries forward valid asset-index entries. Use `-VerifyOnly` to check
the descriptor after installation. Registration without `-Install` is reserved for
repairing previews already installed and verifies the source and installed bytes.

Only register the public installer's allowed asset paths. Keep private experiments
outside public asset paths unless their ownership is recorded. Do not relax the
public installer's protection of unknown or player-modified files.

Before reporting an update-path change complete, run
`tests/local_preview_update.tests.ps1`. Preserve game settings, downloaded packs,
prepared material caches and shaders. Never close the player's game automatically.
