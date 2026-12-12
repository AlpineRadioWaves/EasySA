# EasySA screens (work in progress)

Task screens for the tinySA Ultra (480 x 320, landscape), in the style of
[NanoVNA-DipStick](https://github.com/HamRadioDude/NanoVNA-DipStick):
Signal Check, Band Scan, Transmitter Check, Signal Generator, Filter Test.

| File | What it does |
|---|---|
| `ez_screens.c/.h` | Draws each screen from a plain data model (`ez_model_t`) |
| `dt_gfx.c/.h` | Display list rendered in strips, anti-aliased text (from DipStick, `DT_LANDSCAPE` added) |
| `dt_fonts.c/.h` | Font bitmaps (from DipStick, see `FONTS-LICENSE.md`) |

State: screens drawn in the PC simulator only. Not yet connected to `sa_core.c`
and not yet in the firmware build.

## Simulator

```
cd tools/sim
gcc -O1 -DDT_LANDSCAPE -I../../ez -o ez_sim ez_sim.c ../../ez/ez_screens.c \
    ../../ez/dt_gfx.c ../../ez/dt_fonts.c -lm
mkdir -p out && ./ez_sim
```

Screenshots (PPM) go to `out/`.

GPL v3 or later. Graphics layer and fonts from NanoVNA-DipStick by HamRadioDude.
