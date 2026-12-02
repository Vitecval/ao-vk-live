# 0.8.0 player-report follow-up — private local trial

Reports: Alien Mission performance `d4af0bb7aea9498b9889bdfaff9aa728`,
Windows HDR/ICC ground lighting `57b04a723a5d4b988916e6f5c110cedf`, and
Borderless performance `61e1a06407c94d6e83082e4693b9e234` with its attached log.
No release version is advanced or published by this trial.

## Changes and limits

Scene lifetime: the proxy now sends the observed playfield generation, derived
from playfield pointer, resource ID and outdoor status, to the renderer. A new
generation clears retained shadow geometry even when the resource ID repeats.
It also clears previous-scene lamps, point-shadow cube identities, smoothed
daylight and temporal histories. Stable scene heartbeats keep current state.
This fixes a demonstrable lifetime gap; it is a plausible contributor to the
Alien Mission symptom, not a confirmed reproduction of that player's 22 FPS.

Display colour: presentation explicitly requires an 8-bit UNORM format together
with the SDR sRGB nonlinear colour space. It no longer takes the first UNORM
format without checking the paired colour space, or silently falls back to an
unimplemented HDR/sRGB-image conversion. Internal floating-point scene rendering
and Windows desktop HDR are separate. This hardens format selection; on systems
already choosing the same correct pair it changes no pixels. It does not prove
the Windows HDR lighting report is fixed, and no compensating scene-brightness
change was made without a reproduction.

Diagnostics: swapchain logs include selected format, colour space, present mode,
image count, desktop dimensions/refresh, Windows Advanced Color status and SDR
white level. CPU timings now separate swapchain acquisition, queue submission
and presentation. The supplied Borderless log contains a sample at 25.9 FPS:
38.65 ms per frame, 11.98 ms GPU work, and 27.99 ms in the former combined
acquire/submit/present measure. That supports investigating the presentation
path; it does not identify which call or driver condition is responsible.

The default presentation order remains Mailbox, Immediate, FIFO. A process-local
`RANDYVK_PRESENT_MODE=auto|immediate|mailbox|fifo` override permits comparison;
unsupported requests fall back to the existing automatic order. The local
alternate launcher requests Immediate, which may allow tearing. Neither local
launcher edits saved graphics or Windows settings.

## Completed checks

- Built the x86 live renderer and loader in an isolated build directory.
- Scene-lifetime regression: repeated same-ID mission generations, resource-ID
  changes, null/loading transitions, stable heartbeats and the one-argument
  offline API all passed.
- Format-policy regression: mixed HDR/SDR enumeration ordering, exact colour-space
  pairing, avoiding double sRGB encoding and supported presentation-mode
  overrides/fallbacks passed.
- Existing presentation, display-mode and framebuffer-transaction checks passed.
- Real GPU soak: **299 scene transitions, 11,362 frames, 90.3 seconds**. The same
  resource ID was reused while resolution, render scale, HDR scene rendering,
  weather and resources changed. Resources balanced; the conservative GPU
  profile detected **zero descriptor violations**. Private memory was 423.293 MiB
  at the recorded early comparison point and 423.961 MiB at completion; this is
  a short regression soak, not a four-hour retail stability claim.
- Real Win32 surface checks: windowed/Auto, borderless/Auto,
  borderless/Immediate and borderless/FIFO each accepted **120 presentations**,
  retained matching SDR main-target readbacks and survived a same-size swapchain
  refresh. These small controlled windows do not reproduce retail 1440p/4K load.
- The local monitor query reported HDR capability with Advanced Color disabled:
  **1920×1080, 165 Hz, SDR white 80 nits**. Windows HDR was not toggled by the tests.

Evidence lives in `build/reports-080-followup`: `VERIFIED.json`, focused-check
logs, `surface-*.log`, and `soak-mission/run.log` / `soak.csv`. Local installation
has its own `INSTALL-RESULTS.json`; its presence and successful result establish
installation, independently of this document.

## In-game checks for the user

Use the F: client. Start with **Test graphics - normal delivery.cmd** in
`F:\AO_SInstall\Anarchy Online`.

1. Enter an Alien Mission with enhancements already on. Record FPS immediately
   and after settling. Check whether toggling enhancements still causes a large
   persistent improvement. A second mission instance is useful for the same-ID
   lifetime case.
2. At ICC at night, compare Windows HDR off/on from the same camera, ideally
   without a large game-time change. Capture both images and the renderer log.
   Note whether Auto HDR is enabled separately. This is still an open issue.
3. Compare Use Game Settings and Borderless at 1440p/4K. If Borderless remains
   slow, fully exit that test client and retry the same scene through
   **Test graphics - alternate delivery.cmd**. Record FPS and the renderer log.
   The alternate launch changes presentation delivery only; it is a diagnostic
   comparison, not an approved new default.

The installer changes only the verified local renderer, its receipt and the
two local launch helpers. It verifies that game/loader/settings files, sound
manifests and the 587 native sound replacements remain unchanged. No backups
are made, in accordance with the user's preference. Running clients outside F:
are left running; the F: installation must be idle.

## API references

- [Vulkan surface format/colour-space pairs](https://docs.vulkan.org/refpages/latest/refpages/source/vkGetPhysicalDeviceSurfaceFormatsKHR.html)
- [Vulkan swapchain colour spaces](https://docs.vulkan.org/refpages/latest/refpages/source/VkColorSpaceKHR.html)
- [Windows SDR white-level query and units](https://learn.microsoft.com/en-us/windows/win32/api/wingdi/ns-wingdi-displayconfig_sdr_white_level)
- [Windows Advanced Color guidance](https://learn.microsoft.com/en-us/windows/win32/direct3darticles/high-dynamic-range)
