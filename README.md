# EasySA: task screens for the tinySA Ultra

by OE4JHW

EasySA replaces the menus of the tinySA Ultra with five task screens: pick what
you want to do, read one big number and a verdict. In the spirit of
[NanoVNA-DipStick](https://github.com/HamRadioDude/NanoVNA-DipStick), which does
the same for the NanoVNA-H4.

Built on the [tinySA firmware](https://github.com/erikkaashoek/tinySA) by Erik
Kaashoek (V1.4345). The measuring part is his, unchanged: EasySA changes the
screens, not the instrument.

| Main menu | Signal Check | Band Scan |
|---|---|---|
| ![Main menu](doc/easysa/main-menu.png) | ![Signal Check](doc/easysa/signal-check.png) | ![Band Scan](doc/easysa/band-scan.png) |

| Transmitter Check | Signal Generator | Filter Test |
|---|---|---|
| ![Transmitter Check](doc/easysa/transmitter-check.png) | ![Signal Generator](doc/easysa/signal-generator.png) | ![Filter Test](doc/easysa/filter-test.png) |

The pictures come from the PC simulator (`tools/sim`), which draws with the same
code as the firmware; the numbers in them are made up.

**User manual:** [EasySA User Manual](doc/EasySA-User-Manual.md) (read it here on
GitHub) or as [PDF](doc/EasySA-User-Manual.pdf) to download and print.

**Hardware:** the tinySA Ultra (tinySA4, STM32F303, 4" screen). Not for the
tinySA Basic. Other tinySA4 models have not been tried.

**Status:** 0.36. 0.33 runs on a real tinySA Ultra; 0.34 and 0.35 add the amateur bands 8 m and 4 m in Region 1, 0.36 separate harmonics limits below and above 30 MHz. A hobby project: use it at your
own risk, and keep a backup of your unit (see *Install*).

## The screens

- **Signal Check**: the level of the strongest signal around a frequency, big,
  with a verdict (no signal, very weak to strong), S-meter reading, power in
  watts, the peak frequency and its offset from the target, and the spectrum.
  The jog moves the frequency, a press changes the span (50 kHz to 20 MHz), FREQ
  or a tap on the number opens a keypad. Warns when a signal is strong enough to
  need an attenuator.
- **Band Scan**: the four strongest signals in a band, with what usually sits on
  that frequency (FT8, APRS, calling frequencies, repeaters, LoRaWAN, PMR446 ...).
  The IARU region chosen in Settings (1, 2 or 3) sets the bands: amateur 160 m
  to 23 cm with the region's limits (Region 1 adds 8 m and 4 m, Region 2 adds 1.25 m and 33 cm), and the
  radio and device bands of the region, e.g. PMR446, ISM 868, DAB+ in Region 1;
  FRS/GMRS, MURS, NOAA WX in Region 2; UHF CB in Region 3; the US ISM band
  902-928 MHz (ISM 915) in all of them. The ISM bands and the mobile phone frequencies (700 to
  3700 MHz, 1500 MHz included) have lists of their own, **ISM** and **Cellular network**, and **Custom range** scans a start and stop of your own.
  HOLD keeps the
  peaks, for signals that come and go. **WATERFALL** shows the band over time in
  place of the list. CHECK opens Signal Check on the selected signal.
- **Transmitter Check**: a transmitter's power and its harmonics 2H to 6H in dBc,
  against a limit you choose (-40 to -70 dBc), through an external attenuator
  (0 to 70 dB, set with the jog; the reading is corrected for it). It always
  shows the level at the tinySA's own input: over -10 dBm it says INPUT TOO
  STRONG (the tinySA may add harmonics of its own), over 0 dBm it warns in red.
  ATT TEST measures twice with 10 dB more internal attenuation: if the dBc values
  stay, the harmonics are the transmitter's and the verdict counts.
  The values stay when you release the PTT (HELD) until RESET; a tap on the bars
  opens every harmonic with its frequency on the whole screen (1H in dBm, 2H to
  6H in dBc).
  **Always put enough attenuation before the RF input first** (about 50 to 60 dB
  for 10 W, 60 to 70 dB for 100 W): the absolute maximum of the tinySA Ultra is
  +6 dBm.
- **Signal Generator**: from the CAL port, 10 kHz up; sine to 800 MHz, a square wave
  above (marked, level not calibrated). Frequency, level and AM / FM modulation
  with a 1 kHz tone. The output always starts switched off, and switches off when
  you leave the screen.
- **Filter Test**: the tinySA Ultra has no tracking generator, so this uses a
  broadband noise source: measure it straight into RF first (the reference),
  then with the filter in between. Shows -3 dB width, centre, edges,
  -40 dB width and shape factor for a band pass, the corner for a low or high
  pass, and the insertion loss. How deep it can see depends on how far the noise
  source is above the tinySA's noise floor.
- **Settings**: theme (orange, blue, night, day, phosphor), IARU region, date and
  time (the clock that names the files on the SD card), Ultra
  mode (for the bands above 800 MHz), the **self test** (the original firmware's
  14 tests, CAL to RF with the short cable, shown as a list with pass / fail and
  the cause), touch calibration with five points, the greeting at power on
  (a nod to a 1983 film), firmware update (DFU).
- **SAVE BMP / SAVE CSV** in the status bar: the screen as a picture, the
  measurement as a table, on the microSD card.
- **SD card as USB drive** (copy the files without taking the card out) and
  **Install firmware from SD card** (switch to the original firmware, or to a new
  EasySA, without a computer).

Kept over power off (battery backed registers, the flash with your calibration
is not touched): theme, IARU region, greeting on/off, the frequencies and bands
of every screen, attenuator, limit and the generator's settings.

**Controls:** the jog moves (frequency, list, value), a short press does the
main thing of the screen, a long press goes back to the main menu. The keys
along the bottom and the list rows also work by touch.

**What is gone compared with the original firmware:** its menus and graph
screens, level calibration, the file browser. (Saving to the SD card is back
since 0.17: SAVE BMP and SAVE CSV in the status bar.) The USB console
still works, so PC programs can still drive the tinySA. For anything EasySA
does not do, flash the original firmware again: your calibration stays.

## EasySA Lite for the small tinySA

**EasySA Lite** is EasySA cut down for the tinySA Basic (2.8" screen, STM32F072):
Signal Check, Band Scan, TX Check and Signal Generator on the 320 x 240 screen.
EasySA Lite 0.6 runs on a real tinySA Basic, with three themes; 0.7 and 0.8 add the bands 8 m and 4 m in Region 1, 0.9 separate harmonics limits below and above 30 MHz; install it with the [Web Flasher](https://alpineradiowaves.github.io/EasySA/#flasher).
See [ez/lite/README.md](ez/lite/README.md).
**Do not flash EasySA Lite on a tinySA Ultra, nor EasySA on a tinySA Basic.**

## In the browser

The [EasySA website](https://alpineradiowaves.github.io/EasySA/) (9 languages) has a
**Web Flasher** and a **Web App**: screen mirror, spectrum (live, max hold, average,
markers, CSV / PNG) and signal generator, in Chrome or Edge over USB, without any program.
A demo device shows it without a tinySA.

## Install

**Easiest: the [Web Flasher](https://alpineradiowaves.github.io/EasySA/#flasher)** on the [EasySA website](https://alpineradiowaves.github.io/EasySA/): install EasySA
from Chrome, Edge, Opera or Brave over USB, without any program. It keeps the calibration.
On Windows it needs the WinUSB driver once (Zadig), on Linux a udev rule; the page explains both.

1. Download `EasySA-x.y-tinySA-Ultra.bin` from the
   [Releases](../../releases) page and check its SHA-256 against the one there.
2. Put the tinySA Ultra in update (DFU) mode: hold the jog in while switching
   on (the screen stays dark), or type `reset dfu` in a terminal on its USB
   serial port, or in EasySA Settings → Firmware update (press twice).
3. Back up first (firmware, settings and calibration):
   ```
   dfu-util -d 0483:df11 -a 0 -s 0x08000000:262144 -U tinysa-backup.bin
   ```
4. Flash:
   ```
   dfu-util -d 0483:df11 -a 0 -s 0x08000000:leave -D EasySA-x.y-tinySA-Ultra.bin
   ```

**STM32CubeProgrammer** works too: version 2.20.0 flashes EasySA over USB (DFU),
address `0x08000000`; version 2.24.0 refuses it with "Error: Operation exceeds
memory limits". Then use 2.20.0 or dfu-util.

To go back, flash your backup or the original firmware the same way.

dfu-util: `sudo apt install dfu-util` (Linux), `brew install dfu-util` (Mac),
or the [Windows binaries](https://dfu-util.sourceforge.net/releases/) (Windows
may need the WinUSB driver for "STM32 BOOTLOADER", e.g. with Zadig).

## The tinySA on the computer: EasySA App

[`tools/app/easysa_app.py`](tools/app/README.md) for Mac and Windows (also Linux): a
spectrum analyzer on the computer (range, RBW, attenuation, live / max hold / average,
markers, zoom, CSV and PNG), the signal generator (frequency, level, AM / FM, RF on/off),
and the tinySA's screen live. Needs Python 3 and `pip3 install pyserial`. Also works with
the original firmware.

![EasySA App](doc/easysa/app-spectrum.png)

## The screen on the computer: EasySA Screen Capture

[`tools/screen/easysa_screen_capture.py`](tools/screen/README.md) shows the tinySA's
screen live on a Mac (also Linux, Windows) over USB; **S** saves a screenshot. It needs Python 3 and `pip3 install pyserial`.
It also works with the original firmware.

```
python3 tools/screen/easysa_screen_capture.py
```

![EasySA Screen Capture](doc/easysa/screen-capture.png)

## Building

```
git clone https://github.com/AlpineRadioWaves/EasySA.git
cd EasySA
git submodule update --init     # ChibiOS
make TARGET=F303 EASY=1        # build-easy/EasySA4.bin
make TARGET=F303               # build/tinySA4.bin, the original firmware, unchanged
```

Needs `arm-none-eabi-gcc` (tested with 13.2).

### Source map

| File | What it does |
|---|---|
| `ez/ez_ui.c` | EasySA in place of `ui.c`: jog and touch (from `ui.c`), the screens' logic and measurements, settings kept in the backup registers |
| `ez/ez_touchcal.c` | Touch calibration from five points: a least squares line per axis, stored in the firmware's own form (tests: `tools/sim/ez_touchcal_test.c`) |
| `ez/ez_screens.c` | Draws each screen from a plain data model (`ez_model_t`), themes |
| `ez/dt_gfx.c` | Display list rendered in strips, anti-aliased text (from DipStick, landscape added) |
| `ez/dt_fonts.c` | Font bitmaps (from DipStick, see `ez/FONTS-LICENSE.md`) |
| `tools/sim/ez_sim.c` | PC simulator: draws every screen with made-up data, saves screenshots |
| `tools/sim/ez_manual.c` | The screenshots of the user manual (`doc/manual/`) |
| `tools/manual/make_pdf.py` | Builds the user manual PDF from `doc/EasySA-User-Manual.md` |
| `plot.c`, `nanovna.h`, `Makefile` | Small `__EASY__` / `EASY=1` changes: the classic graph's buffers hold EasySA's display list |

### Simulator

```
cd tools/sim
gcc -m32 -O1 -DDT_LANDSCAPE -DDT_MAX_PRIMS=135 -DDT_MAX_POINTS=560 -I../../ez -o ez_sim32 \
    ez_sim.c ../../ez/ez_screens.c ../../ez/dt_gfx.c ../../ez/dt_fonts.c -lm
mkdir -p out && ./ez_sim32
```

`-m32` and the two limits make it use the same display list memory as the
firmware, so a screen that would not fit on the tinySA does not fit here either.

## Credits and licenses

- tinySA firmware: Erik Kaashoek, based on the NanoVNA firmware by
  TAKAHASHI Tomohiro (edy555). GPL v3. Its README: [doc/README-tinySA.md](doc/README-tinySA.md).
- Look, graphics layer and fonts: [NanoVNA-DipStick](https://github.com/HamRadioDude/NanoVNA-DipStick)
  by HamRadioDude, GPL v3.
- Text: Atkinson Hyperlegible by the Braille Institute (SIL Open Font License
  1.1), converted to bitmaps; see `ez/FONTS-LICENSE.md`.
- EasySA: GPL v3 or later, see [LICENSE](LICENSE).

Not affiliated with tinySA.org, Erik Kaashoek or HamRadioDude.
