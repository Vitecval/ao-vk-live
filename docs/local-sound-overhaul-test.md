# Local sound overhaul test

This private test targets `F:\AO_SInstall\Anarchy Online`. It is not a published
0.8.1 release. The user authorized experimental filename-based gameplay
assignments and explicitly requested no backups.

The pack installs 587 native sound-file replacements: 392 footsteps, 115 weapon
sounds, 72 nano/spell sounds and 8 environmental sounds. Assignments use the
workshop's existing `catalog/candidate_routes.json`, omit source holds, and
retain the original target sample rate and channel count. Deliveries are PCM16
WAV, converted and fully decoded with the workshop's bundled converter. Existing
numeric event IDs and animation timing are not inferred or changed. Candidate
variants are assigned deterministically across the existing filenames; this
does not establish independent recordings or verified event meanings.

These direct file replacements apply independently of the **Reworked Sound**
switch, which continues to control the separate regional ambience layer.

The complete 3,370-file public catalog and 34 private preparations are installed
under `randy-vk/audio/sound-overhaul-test`, with a searchable
`OPEN SOUND LIBRARY.html`, original license records and the five MP3 demos.
Source masters are copied without changing their bytes. Held material remains
labelled for manual listening and is not selected automatically for gameplay.
Unpublished synthesis holds and raw download archives are excluded.

Music, creature identities and dialogue do not have completed original-to-new
gameplay assignments. Their candidates are available in the listening library;
this test does not implement an adaptive music director, new NPC casting or
creature event hooks. Original music, creature sounds and dialogue stay active.

`tools/local-sound-test.py prepare` checks the entire source library against its
catalog hashes, verifies the 587 original client files against their historical
hashes, prepares the WAV deliveries and decodes every delivery. Preparation
writes only to `build/sound-local-test`.

`tools/local-sound-test.py install --experimental-gameplay` checks that the F:
client is idle, verifies staged deliveries, copies and hashes every library
asset, checks the client again, and replaces the native files using verified
temporary deliveries. No backup copies are made. Installation evidence is in
`build/sound-local-test/INSTALL-RESULTS.json` and the installed library folder.
`gameplay-manifest.json` records every target, source and before/after hash.

The trial requires in-game listening for balance, surface/weapon match, cue
length and transitions. File and decoding checks do not establish artistic or
live-game approval. Test using the F: installation; the separately running
`C:\Funcom\Anarchy Online` clients do not receive this pack.
