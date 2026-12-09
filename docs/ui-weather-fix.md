# Interface brightness during nighttime weather

The F: captures `rvk-frame-234410` and `rvk-frame-234806` show dark controls
and chat text despite full-brightness inventory vertex colours. The world
scene ends before the GUI draws, so this is not the world tone mapper
processing the final interface.

The fixed-function fragment shader applied its nighttime storm attenuation
to every unlit draw when moon lighting was active. That included the GUI's
ARGB4444 atlases and the pointer. The earlier untextured daytime UI check
did not activate that branch.

The weather multiplier now applies to world geometry and processed water
inside the HDR scene. Screen-space interface draws after tone mapping keep
their original colours and alpha blending. World moonlight, weather and
fog remain active.

`tests/ui_weather_render.py` exercises native-format controls, text/shadow
depth ordering, cached interface redraws, direct pointer draws, clear and
stormy nights, daytime and exposure changes. Before the fix, a control
coloured RGB (128, 233, 243) rendered as (38, 69, 72) in the nighttime
storm fixture; the pointer fell from (255, 32, 32) to (75, 9, 9).

Local installation must use `tools/register-local-preview.ps1 -Install`
and a verified independent renderer source. No public release is part of
this correction.
