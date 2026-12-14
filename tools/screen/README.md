# EasySA Screen Capture

Shows the screen of a tinySA Ultra live on a Mac (also Linux and Windows), over USB.
Works with EasySA and with the original tinySA firmware.

![EasySA Screen Capture](../../doc/easysa/screen-capture.png)

## Install (once)

You need Python 3 with Tk, and pyserial:

```
pip3 install pyserial
```

Python from [python.org](https://www.python.org/downloads/) comes with Tk. With
Python from Homebrew, add Tk: `brew install python-tk`.

## Start

Connect the tinySA over USB and switch it on, then:

```
python3 easysa_screen_capture.py
```

It finds the tinySA by itself. Options:

| Option | What it does |
|---|---|
| `--scale 2` | Window twice as large |
| `--port /dev/cu.usbmodem4001` | Use this serial port (if it is not found) |
| `--list` | List the serial ports |
| `--poll` | The slower way: read the whole screen again and again |

## In the window

| Key / click | What it does |
|---|---|
| Click on the picture | Touches the tinySA screen there: you can work the tinySA from the computer |
| The **JOG** beside the picture | Click ▲ to turn it up, ▼ down (hold to repeat), **PUSH** to press it (EasySA 0.23 and newer) |
| Arrow keys, mouse wheel | Turn the jog too; **Enter** presses it |
| **S** or **Save** | Screenshot (PNG) on the Desktop |
| **R** | Read the whole screen again |
| **Space** or **Pause** | Stop / continue the live view |
| **1** / **2** | Size 1x / 2x |
| **Q** | Quit |

**Quit with Q or the window's close button.** Then it tells the tinySA to stop sending.
If the program was killed, the next start switches the sending off.

## How it works

It reads the whole screen once (`capture`, raw, so the colours are exact). Then the tinySA sends every part of the screen
as it draws it (`refresh`), so the computer shows it as fast as the tinySA draws it (up to
25 pictures a second). EasySA sends the parts packed (`capture rle`, `refresh rle`), the
original firmware raw. When the tinySA is busy, for example while it changes screens, the
program waits: only a lost USB cable counts as a lost connection.

GPL v3 or later, part of [EasySA](../../README.md) by OE4JHW.
