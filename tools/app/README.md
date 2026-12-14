# EasySA App

The tinySA Ultra from a Mac or a Windows PC (also Linux), over USB: a spectrum analyzer
on the computer, the signal generator, and the tinySA's screen. For EasySA, and also for
the original tinySA firmware.

![EasySA App](../../doc/easysa/app-spectrum.png)

## Install (once)

Python 3 with Tk ([python.org](https://www.python.org/downloads/) has it; on a Mac with
Homebrew also `brew install python-tk`), then:

```
pip3 install pyserial
pip3 install pillow        # only for saving the spectrum as PNG
```

On Windows use `py -m pip install pyserial pillow`.

## Start

Connect the tinySA, switch it on, then:

```
python3 easysa_app.py                 (Windows: py easysa_app.py)
```

It finds the tinySA by itself (`--port COM5` or `--port /dev/cu.usbmodem4001` names the
port, `--list` lists the ports). While the app uses the tinySA, EasySA shows
*Controlled by the computer*; a touch on the tinySA takes it back. When you close the app,
the tinySA gets back its settings (RBW and attenuation auto) and EasySA starts in its main
menu.

## Spectrum

| | |
|---|---|
| Start / Stop, Center / Span (MHz) | The range; Enter takes it. Above 800 MHz switch on Ultra mode in EasySA's Settings. |
| Points | 101 to 5001 points a sweep |
| RBW, Atten. | Resolution bandwidth (auto or 1 to 850 kHz) and input attenuation (auto or 0 to 30 dB) |
| Run / Stop, Single | Sweep again and again, or once |
| Live, Max hold, Average | The traces shown; Average over 2 to 32 sweeps; Clear starts max hold and average again |
| Top, dB / div, Auto | The level axis |
| Click on the plot | A marker there (up to four; a click near a marker moves it) |
| Right click | Removes the nearest marker |
| Peak, Next peak | Marker 1 on the highest point, the next marker on the next lower peak |
| Mouse wheel | Zoom in and out around the pointer |
| Drag over the plot | Zoom to that range |
| CSV | Frequency (Hz) and the levels (dBm) of live, max hold and average |
| PNG | A picture of the plot with the markers (needs Pillow) |

## Generator

Frequency in MHz with the kHz after the point (145.500; typing 145,500 works too, in every
number field); under it the steps, down on the
left (- 1 MHz ... - 1 kHz) and up on the right (+ 1 MHz ... + 1 kHz); the mouse wheel on the
field steps 1 kHz. Level (dBm): type 30 and it becomes -30 (the level is always below 0 dBm),
or click one of the keys -10 dBm ... -100 dBm beside it. Modulation off / AM / FM with tone, depth and deviation,
and the **RF** key: **green RF OFF**, **red RF ON** while it sends. The output always starts
off; Escape switches it off. The signal comes from the CAL port.

## Screen

The tinySA works on its own again, and the app shows its screen live (as EasySA Screen
Capture). **x1 / x2 / x3** sets the size, **Save PNG** saves it. Back on Spectrum or Generator, the computer takes over again.

## As a program of its own (PyInstaller)

The icon is in `icon/` (`easysa.icns` for the Mac, `easysa.ico` for Windows; `make_icon.py`
draws it again). With `pip3 install pyinstaller`:

```
Mac:      pyinstaller --windowed --onefile --name "EasySA App" --icon icon/easysa.icns easysa_app.py
Windows:  pyinstaller --windowed --onefile --name "EasySA App" --icon icon/easysa.ico easysa_app.py
```

The program is then in `dist/`. Build it on the system it is for: a Mac makes the .app,
Windows the .exe.

## How it works

Commands over the USB serial port: `ui off` and `pause` (the app takes over), `scanraw` (one
sweep as numbers: 1/32 dB, minus 174 on the Ultra), `rbw`, `attenuate`, `mode output`,
`freq`, `level`, `modulation`, `output`, and for the screen `capture` and `refresh`. When it
closes: `rbw auto`, `attenuate auto`, `resume`, `ui on`.

GPL v3 or later, part of [EasySA](../../README.md) by OE4JHW.
