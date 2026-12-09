# Local snow, rock-pattern and lava preview

This preview builds on the published 0.8.7 renderer. It is not a new public release.

Known snow-painted cliff materials retain their original snow coverage while
exposed stone receives the enhanced surface. Curved, overlapping world-space
regions vary rock offsets, orientation and scale, with corresponding normal-map
transforms. Nearby objects share the same coordinates at their joins. The
Inferno groundgraphic cliff-cap material uses that same stone surface, restricted
to static, depth-writing objects in the captured playfield.

Lava mipmaps filter finished radiance and emissive energy before sampling. The
shader uses derivatives from unwrapped world coordinates across mirrored repeats.
This retains small hot features without a new threshold after minification, and
uses the existing texture allocation and one sample.

Validation records are in `build/rock-material-preview`: real snow and cap renders,
repeat-pattern measurements, repeatability, a supersampled distant-lava comparison,
two interleaved 400-rock performance comparisons, the broader rock renderer suite,
settings/defaults, geometry checks, lava energy preservation and preview-to-public
update checks. A local installation uses the registered-preview helper and keeps
settings, downloaded artwork and prepared caches intact.
