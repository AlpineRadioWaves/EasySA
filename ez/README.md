# EasySA sources

Task screens for the tinySA Ultra (480 x 320, landscape), in the style of
[NanoVNA-DipStick](https://github.com/HamRadioDude/NanoVNA-DipStick):
Signal Check, Band Scan, Transmitter Check, Signal Generator, Filter Test.

| File | What it does |
|---|---|
| `ez_ui.c` | Jog, touch and the logic of every screen (replaces `ui.c`) |
| `ez_screens.c/.h` | Draws each screen from a plain data model (`ez_model_t`) |
| `dt_gfx.c/.h` | Display list rendered in strips, anti-aliased text (from DipStick, `DT_LANDSCAPE` added) |
| `dt_fonts.c/.h` | Font bitmaps (from DipStick, see `FONTS-LICENSE.md`) |

`ez_ui.c` takes the place of `ui.c` in the EasySA build (`make TARGET=F303 EASY=1`).
See the README at the top of the repository.

## Simulator

```
cd tools/sim
gcc -O1 -DDT_LANDSCAPE -I../../ez -o ez_sim ez_sim.c ../../ez/ez_screens.c \
    ../../ez/dt_gfx.c ../../ez/dt_fonts.c -lm
mkdir -p out && ./ez_sim
```

Screenshots (PPM) go to `out/`.

GPL v3 or later. Graphics layer and fonts from NanoVNA-DipStick by HamRadioDude.
