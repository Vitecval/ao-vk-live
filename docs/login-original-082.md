# Enhancements-off login/loading initialization

The latest available F: capture, `rvk-frame-121343`, shows the loading logo,
55 interface draws, login presentation context, pixel lighting off and no
frame generation. It does not itself contain the intermittent white frame.
The current F: log also records enhancements being switched off.

The direct SDR path began rendering with LOAD even when its main framebuffer
had undefined contents. Unlike an authored clear or a previous valid frame,
those pixels must not supply a partial login/loading screen's background.

`target_resize_failure_check --login-original` poisons actual GPU memory white,
discards its defined contents, and draws an authored interface patch without
clearing the colour buffer. Before the fix, readback was `ffffffff` and failed
the opaque-black requirement. The fix clears only the first use of an undefined
main SDR framebuffer to black. Other render targets and subsequent frames keep
their existing load/store behavior.

The regression also checks the interface patch's exact pixels, partial-frame
persistence and initialization after a successful resize. The existing resize
failure test checks that unsuccessful target replacements preserve old pixels,
allocation ownership and recovery. These are controlled Vulkan checks rather
than a retail playback of the intermittent report.
