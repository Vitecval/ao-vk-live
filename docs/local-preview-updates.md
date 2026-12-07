# Updating after a local preview

Horizon accepts an installed asset when its content matches the incoming release
or the previous installation receipt. Local preview installers must record every
public asset they install; updating only the renderer hash leaves artwork looking
like an unrelated player edit when a stable release changes it.

`tools/register-local-preview.ps1` checks explicit independent source files against
their expected SHA-256 values. `-Install` stages verified files and commits them
with the receipt in the normal recoverable installer transaction. Without that
switch it registers already installed, byte-identical preview files. `-VerifyOnly`
performs validation without writes. Arbitrary scans of the game folder cannot
establish ownership.

The descriptor is a JSON object with `format: 1`, `version`, and `files`, each
containing a canonical installer-relative `path`, absolute workspace `source`,
and the tested `sha256`. Only `ao-vk.dll` and paths on the installer asset
allowlist are accepted. User settings, executable patches and unrelated files
are excluded. A source inside the selected game folder is rejected.

The asset verification index is rebound to the new receipt while retaining only
previously verified, still-matching entries. If a prior manual preview already
invalidated the index, rebuilding it requires reading and verifying file content;
timestamps alone do not establish ownership or verification.

The regression test reproduces an unrecorded preview, registers verified source
bytes, updates using the production installer, repeats with an atomic preview,
and checks that personal edits stay protected and unchanged artwork stays indexed.
