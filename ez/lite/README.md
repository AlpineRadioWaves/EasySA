# EasySA Lite: task screens for the tinySA Basic

by OE4JHW

**0.6 runs on a real tinySA Basic; 0.7 and 0.8 add the amateur bands 8 m and 4 m in Region 1, 0.9 separate harmonics limits below and above 30 MHz.** Use at your own risk.

EasySA Lite is EasySA cut down for the small tinySA (the tinySA Basic, 2.8"
screen, STM32F072). The menus of the original firmware are replaced by four task
screens on the 320 x 240 screen. The measuring part is Erik Kaashoek's, unchanged.

EasySA for the tinySA Ultra is described in the [README](../../README.md) at the top of the repository.
**Do not flash EasySA Lite on a tinySA Ultra, nor EasySA on a tinySA Basic.**

| Main menu | Signal Check | Band Scan |
|---|---|---|
| ![Main menu](../../doc/easysa/lite-main-menu.png) | ![Signal Check](../../doc/easysa/lite-signal-check.png) | ![Band Scan](../../doc/easysa/lite-band-scan.png) |

| Transmitter Check | Signal Generator | Keypad |
|---|---|---|
| ![Transmitter Check](../../doc/easysa/lite-transmitter-check.png) | ![Signal Generator](../../doc/easysa/lite-signal-generator.png) | ![Keypad](../../doc/easysa/lite-keypad.png) |

The pictures come from the PC simulator, with made-up numbers.

## The screens

- **Signal Check**: the level of the strongest signal around a frequency, with a
  verdict, S-meter reading, power, the peak frequency and its offset, and the
  spectrum. The jog moves the frequency, a press changes the span (50 kHz to
  20 MHz), FREQ or a tap on the number opens a keypad.
- **Band Scan**: a band from a list (amateur HF, VHF / UHF, radio and devices,
  per IARU region), its spectrum and its four strongest signals with what usually
  sits on that frequency. HOLD keeps the maximum. CHECK opens the selected signal
  in Signal Check.
- **TX Check**: a transmitter through an external attenuator: the
  fundamental, the harmonics 2H to 6H (as far as the input reaches) in dBc
  against a limit, CLEAN or HARMONICS HIGH. Warns above -10 dBm and above 0 dBm
  at the input.
- **Generator**: frequency, level and modulation (AM, FM narrow, FM wide, with
  the tinySA's own fixed depth and deviations). The output always starts off.
- **Settings**: band plan region, theme (orange, black / white, white / black), touch
  calibration, firmware update (DFU). Quicker for the theme: in the main menu, hold the
  jog pressed for 3 seconds.

## Which connector

The tinySA Basic has two inputs and two outputs:

| | LOW | HIGH |
|---|---|---|
| Input | 0.1 to 350 MHz | 240 to 959 MHz |
| Output | up to 350 MHz | 240 to 959 MHz |

EasySA Lite picks the connector from the frequency: up to 350 MHz LOW, above that
HIGH. The status bar says which one (LOW IN, HIGH IN), the generator shows LOW
OUT or HIGH OUT. In TX Check the harmonics stay on the input of the
fundamental: on LOW they end at 350 MHz (2 m: only 2H), on HIGH at 959 MHz.

## What is not in Lite

Compared with EasySA for the tinySA Ultra: Filter Test, Self test, ATT TEST,
the harmonics detail screen, the power explanation, the greeting, the
clock, the SD card functions (the tinySA Basic has no card slot) and the smooth
Atkinson Hyperlegible fonts. Lite uses the bitmap fonts of the original firmware.

The frequencies of Signal Check and the generator are not kept after power off:
the tinySA Basic has one free backup register, which holds the bands, span,
limit, attenuator, step, modulation and region.

## Memory

The tinySA Basic is nearly full with the original firmware. Lite takes the
place of the menus (`ui.c`):

| | Original | EasySA Lite 0.1 |
|---|---|---|
| Flash (116 KB for the firmware) | 109.7 KB | 107.5 KB |
| Free flash | 6.3 KB | 8.5 KB |

RAM (16 KB) is the tight part. Lite draws each part of the screen in strips
through the existing 4 KB display buffer (`ezl_gfx.c`), and keeps its chart and
text buffers in the classic graph's buffers, which never draw in EasySA
(`plot_borrow_memory`). Its own variables take about 1.1 KB.

The deepest drawing path needs about 600 bytes of the 768 byte stack of the
sweep thread (from the compiler's `-fstack-usage`). On a real unit, the console
command `threads` shows how much stack each thread has left: please report it.

The calibration in the flash (from 0x0801D000, after the 116 KB for the firmware) is not touched: the firmware is
about 110 KB and ends well below it.

## Build

```
git submodule update --init      # ChibiOS
make TARGET=F072 EASY=1          # -> build-lite/EasySA-Lite.bin (EasySA Lite, tinySA Basic)
make TARGET=F303 EASY=1          # -> build-easy/EasySA4.bin    (EasySA, tinySA Ultra)
```

The original firmware for the tinySA Basic: `make TARGET=F072`.

## Install

**Easiest: the [Web Flasher](https://alpineradiowaves.github.io/EasySA/#flasher)**
in Chrome or Edge. It recognizes the small tinySA and installs EasySA Lite; the
calibration stays. Or with dfu-util:

1. Put the tinySA Basic in update (DFU) mode: from the original firmware CONFIG
   → DFU, from EasySA Lite Settings → Firmware update (press twice), or with the
   console command `reset dfu`. The screen stays dark.
2. Flash with dfu-util:

```
dfu-util -d 0483:df11 -a 0 -s 0x08000000:leave -D EasySA-Lite.bin
```

To go back, flash the original tinySA firmware from tinysa.org the same way.
The calibration stays in the tinySA.

## Simulator

```
tools/sim/ezl_sim.sh            # screenshots (PPM) to tools/sim/out-lite/
```

## Files

The Lite sources are in `ez/lite/`:

| File | What it does |
|---|---|
| `ezl_ui.c` | Jog, touch and the logic of every screen (replaces `ui.c`) |
| `ezl_screens.c/.h` | Draws each screen from a small data model (`ezl_model_t`) |
| `ezl_gfx.c/.h` | Draws in boxes, strip by strip, with the firmware's fonts |
| `ez/ez_touchcal.c` | Touch calibration fit, shared with EasySA for the Ultra |

EasySA Lite started from EasySA 0.21 and lives in the EasySA repository since
EasySA 0.28. It shares the tinySA firmware and the touch calibration fit with
EasySA for the Ultra; its screens are its own.

`tools/screen/easysa_screen_capture.py` shows the tinySA's screen on a computer
over USB, with EasySA Lite or the original firmware; see
[tools/screen/README.md](../../tools/screen/README.md).

## Credits and licenses

- tinySA firmware: Erik Kaashoek, based on the NanoVNA firmware by
  TAKAHASHI Tomohiro (edy555). GPL v3. Its README: [doc/README-tinySA.md](../../doc/README-tinySA.md).
- Look after [NanoVNA-DipStick](https://github.com/HamRadioDude/NanoVNA-DipStick)
  by HamRadioDude, GPL v3, by way of EasySA.
- EasySA Lite: GPL v3 or later, see [LICENSE](../../LICENSE).

Not affiliated with tinySA.org, Erik Kaashoek or HamRadioDude.
