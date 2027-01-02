# EasySA User Manual

**Task screens for the tinySA Ultra. Version 0.36. By OE4JHW.**

EasySA replaces the menus of the tinySA Ultra with five task screens. Each one
answers one question with a big number and a verdict: how strong is this signal,
what is in this band, is my transmitter clean, and so on. The measuring itself is
the original tinySA firmware by Erik Kaashoek, unchanged.

The pictures in this manual come from the EasySA PC simulator, which draws with
the same code as the firmware. The numbers in them are made up.

---

## Contents

1. [Before you start](#1-before-you-start)
2. [Installing EasySA](#2-installing-easysa)
3. [Controls](#3-controls)
4. [Main menu](#4-main-menu)
5. [Signal Check](#5-signal-check)
6. [Typing a frequency: the keypad](#6-typing-a-frequency-the-keypad)
7. [Band Scan](#7-band-scan)
8. [Transmitter Check](#8-transmitter-check)
9. [Signal Generator](#9-signal-generator)
10. [Filter Test](#10-filter-test)
11. [Settings](#11-settings)
12. [Self test](#12-self-test)
13. [What is kept over power off](#13-what-is-kept-over-power-off)
14. [Troubleshooting](#14-troubleshooting)
15. [Going back to the original firmware](#15-going-back-to-the-original-firmware)
16. [The tinySA on the computer](#16-the-tinysa-on-the-computer)
17. [Version history](#17-version-history)

---

## 1. Before you start

**Hardware.** EasySA is for the **tinySA Ultra** (4" screen, STM32F303). It is
not for the tinySA Basic. Other tinySA Ultra models have not been tried.

**The two connectors.**

| Connector | What it is |
|---|---|
| **RF** | The input. Everything EasySA measures comes in here. |
| **CAL** | The output: the calibration signal for the self test, and the Signal Generator. |

**Protect the input.** The absolute maximum at the RF input of the tinySA Ultra
is **+6 dBm** (4 mW). A transmitter connected straight to RF will destroy the
input. Always put enough attenuation in front of it first (see
[Transmitter Check](#8-transmitter-check)). EasySA warns you about strong
signals, but only once the signal is already there.

**Calibration.** EasySA uses the calibration stored in your tinySA, and never
changes it. If you want to redo the level calibration, do it with the original
firmware (see [section 15](#15-going-back-to-the-original-firmware)).

---

## 2. Installing EasySA

**The WebFlasher, from the browser.** Open
<https://alpineradiowaves.github.io/EasySA/#flasher> in **Chrome, Edge, Opera
or Brave** (Firefox and Safari cannot reach USB devices). Then:

1. Choose **Latest EasySA**, or a .bin file on your computer.
2. Put the tinySA in update mode (step 1 below): the screen stays dark. Connect
   it with a USB data cable.
3. Press **Connect** and choose *STM32 BOOTLOADER* in the browser's list.
4. Press **Install**. It erases, writes and reads everything back to check,
   in about half a minute, and the tinySA restarts with EasySA.

The WebFlasher only erases the firmware area: your calibration and settings
stay. It checks the file first (a tinySA Ultra firmware, at most 240 KB) and
refuses the basic tinySA. It installs the original firmware the same way.
On **Windows**, the browser needs the WinUSB driver for the update mode once
(with Zadig; the page explains it). On **Linux**, it needs a udev rule (also
on the page). macOS needs nothing.

**The easy way, without a computer program.** If your tinySA already runs EasySA
0.21 or newer, or the original firmware 1.4-245 or newer (it has STORAGE →
UPDATE FIRMWARE), copy the .bin file to the microSD card and install it from
there:

- in EasySA: Settings → *Install firmware from SD card* (section 11);
- in the original firmware: STORAGE → UPDATE FIRMWARE.

To copy the file without taking the card out, use *SD card as USB drive* in
EasySA, or STORAGE → USB DISK in the original firmware. The rest of this section
is the way with a computer and DFU: for older firmware, or to make a backup.

**With DFU.** You need the firmware file `EasySA-0.36-tinySA-Ultra.bin` from the
[Releases](https://github.com/AlpineRadioWaves/EasySA/releases) page and the
program **dfu-util**:

- Linux: `sudo apt install dfu-util` (Debian, Ubuntu, Raspberry Pi OS)
- Mac: `brew install dfu-util`
- Windows: the binaries from <https://dfu-util.sourceforge.net/releases/>.
  Windows may also need the WinUSB driver for "STM32 BOOTLOADER", which you can
  install with Zadig.

Use a USB cable that carries data, not a charge-only cable.

**STM32CubeProgrammer** works too: version **2.20.0** flashes EasySA over USB
(DFU), start address `0x08000000`. Version 2.24.0 refuses it with *Error:
Operation exceeds memory limits*. If you get that message, go back to 2.20.0 or
use dfu-util.

**Step 1: update mode.** Put the tinySA in update (DFU) mode in one of these ways:

- Hold the jog pressed in while you switch the tinySA on.
- From a terminal program on the tinySA's USB serial port: type `reset dfu`
  and Enter (works in the original firmware and in EasySA).
- In EasySA: Settings → Firmware update (DFU), pressed twice.

In update mode the screen stays dark. Connect it to the computer.

**Step 2: back up.** This saves the firmware, your settings and your calibration:

```
dfu-util -d 0483:df11 -a 0 -s 0x08000000:262144 -U tinysa-backup.bin
```

Keep `tinysa-backup.bin` somewhere safe.

**Step 3: flash EasySA.**

```
dfu-util -d 0483:df11 -a 0 -s 0x08000000:leave -D EasySA-0.36-tinySA-Ultra.bin
```

The tinySA restarts with the EasySA main menu. Your calibration is kept.

Flashing cannot damage the tinySA: the update mode is built into the chip and
cannot be overwritten, so you can always flash again.

**Updates later:** a new EasySA goes the easy way: the .bin on the SD card, then
Settings → *Install firmware from SD card*.

---

## 3. Controls

EasySA works with the **jog** (the small lever: up, down and press) and with the
**touch screen**. Everything can be done with the jog alone.

| Jog | What it does |
|---|---|
| **Up / down** | Moves: through a list, the frequency, a value. Hold it to keep moving. |
| **Short press** | The main thing of the screen: open, change, the next field. |
| **Long press** (half a second) | Back: to the main menu, or one level up in a list. |

**Touch.** The keys along the bottom of every screen work by touch. In lists, tap
a row to select it and tap it again to open it.

**The status bar** at the top shows, from left to right: the EZ badge, the
title of the screen, and on the right the most important settings of the screen
(for example the RBW, the band, or the external attenuator), the keys
**SAVE CSV** and **SAVE BMP**, and the battery. A setting shown in red needs your
attention. If the bar is full, the least important settings are left out.

**Saving to the SD card.** Put a microSD card (FAT32) in the tinySA. Then:

| Key | What it saves |
|---|---|
| **SAVE BMP** | The screen as a picture (BMP, 480 x 320), on every screen. |
| **SAVE CSV** | The measurement as a table, on the measuring screens: Signal Check, Band Scan and Filter Test save every point of the sweep (frequency in Hz, level in dBm, in the Filter Test the response in dB); the Transmitter Check saves the harmonics (1H to 6H: frequency, dBm, dBc). |

The name comes from the tinySA's clock (set it in [Settings](#11-settings), *Date and time*), e.g. `EZ_261213_180512.bmp` (year, month,
day, hour, minute, second), and the tinySA shows it for a moment. Without a card
it says *No SD card inserted*. Spreadsheets such as Excel open the CSV files; the
decimal point is a dot, so in a German Excel use Data → From Text/CSV.

**Colours.** The orange key is the main action of the screen. Green means good,
red means a warning or a failure.

---

## 4. Main menu

![Main menu](manual/01-main-menu.png)

The tinySA starts here. Each line is one task; on the right you see its last
setting (the frequency of Signal Check, the band of Band Scan, ...). The panel on
the right says what the selected task does.

- **Jog up / down** or **UP / DOWN**: select a task.
- **Press** or **OPEN**, or tap the line again: open it.
- **DISPLAY ▲▼**: turn the screen upside down (see below).

In the main menu the tinySA does not measure, and the generator is off.

**DISPLAY ▲▼** (the right key in the main menu) turns the screen upside down, for
example when the tinySA stands the other way round in a holder or the cables come
from the other side. EasySA asks first (**TURN** or **CANCEL**), so it does not
happen by mistake. The touch and the jog turn with the screen. Press DISPLAY ▲▼
again to turn it back; the setting is kept over power off.

![Turn the display?](manual/01c-turn-display.png)

---

## 5. Signal Check

*How strong is a signal, and is it on the right frequency?*

![Signal Check](manual/02-signal-check.png)

Signal Check sweeps a small span around a **target** frequency and shows the
**strongest signal** in it.

**What you see**

- **LEVEL AT PEAK**: the level of the strongest signal, in dBm.
- **The verdict and the squares**:

  | Level | Verdict | Squares |
  |---|---|---|
  | -30 dBm or more | STRONG | 5 |
  | -50 to -30 dBm | GOOD | 4 |
  | -70 to -50 dBm | MEDIUM | 3 |
  | -90 to -70 dBm | WEAK | 2 |
  | below -90 dBm | VERY WEAK | 1 |
  | less than 6 dB above the noise | NO SIGNAL | none |

- Under the verdict: the **S-meter** reading (S9 is -73 dBm below 30 MHz and
  -93 dBm above, 6 dB per S unit) and the **power** in watts.
- **TARGET**: the frequency you set. **PEAK AT**: where the strongest signal is.
  **OFFSET**: how far it is from the target.
- **SPAN**: how wide the sweep is.
- The **chart** on the right: the spectrum. The dashed line is the target, the
  solid line with the triangle is the peak.

**Controls**

| Control | What it does |
|---|---|
| Jog up / down, ◀ / ▶ | Move the target by a tenth of the span |
| Jog press, **SPAN** | Next span: 50 kHz, 200 kHz, 1 MHz, 5 MHz, 20 MHz |
| **FREQ**, or tap the big number | Type a frequency ([keypad](#6-typing-a-frequency-the-keypad)) |
| **MENU**, long press | Main menu |

**Warning.** Above -10 dBm a red bar appears: *Very strong signal: put an
attenuator before the RF input.*

**Tip.** To find a signal whose frequency you only roughly know, start with a
wide span (20 MHz), then narrow it down. Or use [Band Scan](#7-band-scan) and
press CHECK on the signal.

---

## 6. Typing a frequency: the keypad

![Keypad](manual/03-keypad.png)

The keypad opens from Signal Check (FREQ), the Signal Generator (FREQ) and the
Filter Test (START, STOP).

1. Type the number with the digits and the point. **DEL** removes the last
   character.
2. Finish with the **unit**: **GHz**, **MHz** or **kHz**. The unit key enters
   the value.

For example 145.5 MHz: type `1 4 5 . 5`, then **MHz**.

**CANCEL** or a long press closes the keypad without a change. With the jog, move
through the keys with up / down and press to use the marked key.

A frequency outside the range of the tinySA is set to the nearest one it can do.

---

## 7. Band Scan

*Which signals are in a band?*

![Band Scan](manual/04-band-scan.png)

Band Scan sweeps a whole band and lists its **four strongest signals**. A signal
counts if it is at least 10 dB above the noise.

**What you see**

- The chart of the band, with the signals numbered. The selected one is marked.
- The list: frequency, level in dBm, the same as **power in mW** (milliwatt;
  below 0.1 mW with a power of ten: 7.59e-5 means 0.0000759 mW, that is
  -41.2 dBm), a strength bar (from -120 to -20 dBm) and, where
  the frequency is a known one, what **usually** sits there: FT8, APRS, the FM and
  SSB calling frequencies, repeaters, ISM devices, PMR446, LoRaWAN, the airband
  emergency frequency; in Region 2 also NOAA WX, FRS/GMRS and MURS, in Region 3
  UHF CB. The calling, APRS and repeater frequencies follow the IARU region in
  [Settings](#11-settings). This is only a hint from a table: it says what is
  normally on that frequency, not what this signal is.

**What 7.59e-5 means.** Tap a value in the **POWER mW** column (or its heading)
and EasySA explains it on the whole screen: the level in dBm, the same in mW
with the power of ten and written out (7.59e-5 mW = 0.0000759 mW = 75.9 nW), and
how to read it: *e-5* means times ten to the power -5, so the decimal point
moves 5 places to the left. Every 10 dB is a factor of ten: 0 dBm = 1 mW,
-10 dBm = 0.1 mW, -20 dBm = 0.01 mW, -30 dBm = 0.001 mW. A tap, a key or the jog
closes it.

![What a power value means](manual/04b-band-scan-power-info.png)

**Controls**

| Control | What it does |
|---|---|
| Jog up / down | Select a signal |
| Jog press, **CHECK**, or tap the selected row | Open [Signal Check](#5-signal-check) on that signal |
| **HOLD** / **LIVE** | Hold the peaks, or show the live sweep |
| **WATERFALL** / **LIST** | Show the waterfall in place of the list, or the list again |
| **BAND** | Choose another band |
| **MENU**, long press | Main menu |

**HOLD** keeps the highest level seen at every frequency. Use it for signals that
come and go (APRS, LoRa, a key fob): leave it running and the short bursts stay
on the chart. The status bar shows MAX HOLD.

**Waterfall**

![Band Scan with the waterfall](manual/04c-waterfall.png)

**WATERFALL** shows the band over time in place of the list: every sweep adds one
line on top, and the older lines move down. The colors show the level, from blue
(the noise) through green to red (strong); the bar in the heading gives the scale
in dBm, from just under the noise to 70 dB above it. The waterfall stands exactly
under the chart, so a signal is right under its peak.

What it shows at a glance: a carrier that stays (a line), a conversation (blocks
with gaps), short bursts such as APRS or a key fob (short dashes), a weak signal
that comes and goes. About 100 lines fit; how much time that is depends on how
long a sweep of the band takes.

- **HOLD** pauses the waterfall; **LIVE** lets it run on.
- **LIST** shows the list again; the waterfall starts empty when you come back,
  and also after a change of band.
- **SAVE BMP** saves the screen with the waterfall; the message about the file
  appears in the heading of the waterfall.
- The waterfall is kept only on the display: it is not saved over power off.

**Choosing a band**

![Band groups](manual/05-band-groups.png) ![Band list](manual/06-band-list.png)

**BAND** first shows the three groups and *Custom range*, with the one in use marked. Choose a
group to see its bands, then choose the band: the scan starts on it. **BACK** in
the bands returns to the groups, and **BACK** in the groups returns to the scan
without a change. The Transmitter Check chooses its band the same way.

| Group | Bands |
|---|---|
| Amateur HF | 160 m, 80 m, 40 m, 30 m, 20 m, 17 m, 15 m, 12 m, 10 m |
| Amateur VHF / UHF | 6 m, 2 m, 70 cm, 23 cm; in Region 1 also 8 m and 4 m, in Region 2 also 1.25 m and 33 cm |
| Radio and devices | depends on the region, see below; its last lines, **ISM** and **Cellular network**, open lists of their own |
| Custom range | your own start and stop, see below |

The lists are sorted by frequency and show each band's exact limits.

**IARU region.** The amateur bands are not the same everywhere. Choose your
region once in [Settings](#11-settings) (*IARU region*); the band limits, and
the radio and device bands, and the names Band Scan gives to calling, APRS and
repeater frequencies, follow it. Region 1 is the default.

| Band | Region 1 (Europe, Africa, Middle East) | Region 2 (Americas) | Region 3 (Asia, Pacific) |
|---|---|---|---|
| 160 m | 1810-2000 kHz | 1800-2000 kHz | 1800-2000 kHz |
| 80 m | 3500-3800 kHz | 3500-4000 kHz | 3500-3900 kHz |
| 40 m | 7000-7200 kHz | 7000-7300 kHz | 7000-7200 kHz |
| 8 m | 40-41 MHz | - | - |
| 6 m | 50-52 MHz | 50-54 MHz | 50-54 MHz |
| 4 m | 70-70.5 MHz | - | - |
| 2 m | 144-146 MHz | 144-148 MHz | 144-148 MHz |
| 1.25 m | - | 222-225 MHz | - |
| 70 cm | 430-440 MHz | 420-450 MHz | 430-440 MHz |
| 33 cm | - | 902-928 MHz | - |

30 m to 10 m and 23 cm are the same in all regions. These are the region's
limits: your country's licence may allow less (or, on 6 m in Region 1, more or
less than 50-52 MHz). **8 m and 4 m** are amateur bands in some countries of
Region 1 only, often with other limits: check your licence before you transmit.

![Band list in Region 2](manual/06b-band-list-region2.png)

**Radio and devices** differ even more, because they follow national rules.
Region 1 has the European bands, Region 2 those of the USA and Canada, Region 3
what is common in Asia and the Pacific:

| Region | Radio and devices |
|---|---|
| 1 | CB, FM radio (87.5-108 MHz), Airband, DAB+, PMR446, WiFi 2.4; **ISM**; **Cellular network** |
| 2 | CB, FM radio (88-108 MHz), Airband, MURS, NOAA WX, FRS/GMRS, WiFi 2.4; **ISM**; **Cellular network** |
| 3 | CB, FM radio (76-108 MHz, with Japan's band), Airband, DAB+, UHF CB (Australia, New Zealand), WiFi 2.4; **ISM**; **Cellular network** |

**ISM** and **Cellular network**, the last lines of *Radio and devices*, open
lists of their own (BACK returns to *Radio and devices*).

**ISM:** Region 1: ISM 433, ISM 868, ISM 915. Region 2: ISM 915. Region 3: ISM 433, ISM 915.

**Cellular network** shows the frequencies used for mobile phones around the
world (GSM, LTE and 5G NR alike), the same list in every region. The ranges are
the downlink, what the base stations send:

| Line | Range | Line | Range |
|---|---|---|---|
| 700 MHz | 729-803 MHz | 1900 MHz | 1930-1995 MHz |
| 800 MHz | 791-821 MHz | 2100 MHz | 2110-2200 MHz |
| 850 MHz | 869-894 MHz | 2300 MHz | 2300-2400 MHz |
| 900 MHz | 925-960 MHz | 2600 MHz | 2496-2690 MHz |
| 1500 MHz | 1427-1518 MHz | 3500 MHz | 3300-3800 MHz |
| 1800 MHz | 1805-1880 MHz | 3700 MHz | 3700-4200 MHz |

The lines are named by frequency only, because one range is used by several
systems: 900 MHz, for example, carries GSM, LTE and 5G NR, depending on the
country and the operator. Some ranges overlap (700 / 800 MHz, 3500 / 3700 MHz),
as they do in the 3GPP band plans. 1500 MHz is a downlink-only band (bands 32,
1452-1492 MHz, and 75 / n75 for the whole range): base stations add it to
700 or 800 MHz for more data, so it shows up where there is a lot of traffic. Transmitter Check offers the same lists.

**What you see in a cellular band:** base stations send all the time, so a Band
Scan shows wide, flat blocks: about 5 MHz wide for LTE, 10 to 100 MHz for 5G NR,
and narrow 200 kHz carriers for GSM. The level shown depends on the RBW, so
compare blocks at the same RBW. Phones send on other frequencies (the uplink),
which these lines do not cover; use **Custom range** for them.

Bands above 800 MHz (900 MHz on the ZS406 and ZS407) need Ultra mode; the list shows
them in red without it.

![Cellular network](manual/06e-cellular.png)

**Custom range** (the last line of the groups) scans a range of your own:
*Start* and *Stop* open the keypad (type the frequency, then its unit),
*Use this range* starts the scan on it. The range is kept over power off and is
shown as *Custom* in the main menu. The Transmitter Check can use it too.

![Custom range](manual/06f-custom-range.png)

The mobile phone bands (LTE, GSM, Cell) show the downlink: what the base
stations send, which is what you can see from anywhere.

ISM 915 is the US ISM band, 902-928 MHz; it is in the list in every region,
for devices made for the US market (and LoRa in Australia, 915-928 MHz).

![Radio and devices in Region 1](manual/06d-devices-region1.png) ![Radio and devices in Region 2](manual/06c-devices-region2.png)

**Bands above the normal range** need **Ultra mode** (see
[Settings](#11-settings)). Without Ultra mode the tinySA Ultra goes up to
800 MHz (900 MHz on some hardware versions), so 23 cm, GSM 900 and WiFi 2.4
always need it, and LTE 800, ISM 868 and ISM 915 may. A band the tinySA cannot reach is
shown with its range in red, and Band Scan says *This band is above ...*
instead of measuring.

---

## 8. Transmitter Check

*How much power does my transmitter put out, and are its harmonics low enough?*

![Transmitter Check](manual/07-transmitter-check.png)

> **Never connect a transmitter straight to the tinySA.** The absolute maximum
> at RF is +6 dBm. Use a power attenuator rated for the transmitter's power, and
> enough of it: as a rule of thumb about 50 to 60 dB for 10 W and 60 to 70 dB
> for 100 W. Start with the lowest transmit power.

**Setting up**

1. Transmitter → power attenuator → RF input of the tinySA.
2. Open Transmitter Check, choose the **band** with BAND.
3. Set the **external attenuator** to the value of your attenuator with the jog
   (or ATT): 0 to 70 dB in 10 dB steps.
4. Choose your **limit** for the harmonics with LIMIT: -40, -43, -50, -60 or
   -70 dBc. There are two, and EasySA takes the one for your band: for
   transmitters **below 30 MHz** (-43 dBc at first) and **from 30 MHz up**
   (-60 dBc at first). LIMIT changes the one in use; both are kept. In a custom
   range the frequency of the signal decides. Which limit applies to you depends
   on your licence and country: check it yourself.
5. Key the transmitter.

**How it measures.** EasySA sweeps the band and finds the strongest signal: the
fundamental, **1H**. It then measures 1H and each harmonic (**2H**, **3H**, ... up
to **6H**) with a narrow sweep of its own, and starts again. Each value is shown
as soon as it is measured. Harmonics above the frequency limit of the tinySA are
left out (without Ultra mode: above 800 or 900 MHz, depending on the hardware).

**Held values.** When you release the PTT, the values stay on the screen and the
status bar shows **HELD**. Key again and they are measured afresh. **RESET**
clears them. If the transmitter comes back on another frequency, EasySA starts
over by itself. Changing the attenuator or the band also clears them.

**What you see**

- **FUNDAMENTAL**: the transmitter's power, in dBm and in watts, corrected for
  your attenuator.
- **The verdict**:

  | Verdict | Meaning |
  |---|---|
  | CLEAN | Every harmonic is at or below the limit |
  | HARMONICS HIGH | At least one harmonic is above the limit |
  | INPUT TOO STRONG | More than -10 dBm reaches the tinySA: no verdict, unless [ATT TEST](#att-test) passed |
  | TINYSA HARMONICS | ATT TEST found harmonics made inside the tinySA: add external attenuation |
  | ATT TEST | ATT TEST is running: keep the transmitter keyed |
  | MEASURING | Not every harmonic is measured yet: keep transmitting |
  | INCOMPLETE | The PTT was released before every harmonic was measured: key longer |
  | NO SIGNAL | Nothing yet: no signal 20 dB above the noise in the band |

- **The bars**: the fundamental 1H (0 dBc) and each harmonic 2H to 6H in dBc,
  with the limit as a dashed line. Green bars are below the limit, red ones
  above. **Tap the bars** (or press the jog) for the big harmonics view.
- **WORST**: the highest harmonic. **MARGIN**: how far it is below the limit.
- **EXTERNAL ATTENUATOR**: the value you set.
- **AT THE RF INPUT**: what really reaches the tinySA, whatever the attenuator
  setting, while the shown fundamental was measured.

![Held values](manual/07b-transmitter-check-held.png)

**The harmonics view**

![Harmonics](manual/07c-harmonics.png)

A tap on the bars, or a press of the jog, opens every harmonic on the whole
screen: its **frequency**, its **level** (the fundamental 1H in **dBm**, the
harmonics 2H to 6H in **dBc**, that is below the fundamental) and a long bar,
with the limit as a dashed red line. Under the list: the verdict, the worst harmonic
and the margin. The measurement goes on and the view updates. A tap on the list,
**BACK** or a long press returns; **RESET** clears the values; **ATT TEST** checks
where the harmonics come from (below).

**Too much at the input**

The warnings below follow every sweep, held values or not.

![Input too strong](manual/08-transmitter-check-too-strong.png)

For a harmonics measurement the tinySA should get about **-20 to -10 dBm**.
Above that it makes harmonics of its own, and the numbers would be wrong:

- **Over -10 dBm:** the verdict is *INPUT TOO STRONG*, and a red bar says *add
  attenuation, or ATT TEST (tap the bars)*.
- **Over 0 dBm:** *DANGER: over 0 dBm at the RF input (max +6). Add attenuation
  now.* Stop transmitting and add attenuation.

<a id="att-test"></a>**ATT TEST: whose harmonics are they?**

The -10 dBm limit is on the safe side. Between -10 and 0 dBm the measurement may
well be right, and ATT TEST finds out. The tinySA has an internal attenuator of
0 to 31 dB in front of its mixer; normally it sets it by itself (AUTO). ATT TEST
measures 1H to 6H twice, with the internal attenuator fixed and 10 dB more in
the second round. The levels are corrected for the attenuator, so:

- a harmonic **of the transmitter** reads the same dBc both times;
- a harmonic **made inside the tinySA** reads lower with more attenuation
  (a 2nd harmonic about 10 dB lower).

How to use it: key the transmitter, open the harmonics view (tap the bars or
press the jog), press **ATT TEST** and keep transmitting until it ends (two
rounds, a few seconds). Then the attenuator goes back to AUTO.

| Result | Meaning |
|---|---|
| **ATT TEST OK** (status bar), *changed x dB at most* | No harmonic changed more than 3 dB: they are the transmitter's. The verdict counts, also between -10 and 0 dBm. |
| **TINYSA HARMONICS**, *nH changed x dB with 10 dB more inside* | The tinySA makes harmonic n itself: add external attenuation and measure again. |
| *ATT TEST stopped* | The PTT was released, or you left the screen, or pressed STOP TEST. |
| *key the transmitter first* | ATT TEST needs a signal, and at least 2H in range. |

A harmonic in the noise in both rounds says nothing and is left out; one clear in
one round only counts with what it surely changed. The OK holds until RESET, a
new attenuator value, a new frequency, or 3 dB more power at the input. Over
0 dBm ATT TEST does not run: there is only one answer, more attenuation.

![ATT TEST running](manual/07d-att-test-running.png) ![ATT TEST OK](manual/07e-att-test-ok.png)

![ATT TEST: the tinySA's own harmonics](manual/07f-att-test-fail.png)

**Controls**

| Control | What it does |
|---|---|
| Jog up / down | External attenuator ±10 dB |
| **ATT** | External attenuator +10 dB (after 70: back to 0) |
| **LIMIT** | Next limit, for bands below 30 MHz and from 30 MHz up separately |
| **BAND** | Choose the band: first the group, then the band ([as in Band Scan](#7-band-scan)) |
| **RESET** | Clear the measured values and start again |
| Jog press, tap on the bars | The harmonics view (with **ATT TEST**) |
| **MENU**, long press | Main menu |

The external attenuator only counts in Transmitter Check. The other screens
measure without it.

---

## 9. Signal Generator

*A test signal from the CAL port.*

![Signal Generator](manual/09-signal-generator.png)

The generator sends a signal of the frequency and level you set from the
**CAL** connector.

**The fields.** The marked field (orange bar) is the one the jog changes:

| Field | Jog up / down |
|---|---|
| **FREQUENCY** | ± the jog step: 1 kHz, 10 kHz, 100 kHz, 1 MHz or 10 MHz (choose it with STEP) |
| **LEVEL** | ± 1 dB. The range the tinySA can do is shown on the right. |
| **MODULATION** | OFF, AM 30 %, AM 80 %, FM 2.5 kHz, FM 5 kHz, FM 75 kHz deviation, all with a 1 kHz tone |

**Controls**

| Control | What it does |
|---|---|
| Jog press, **FIELD**, or tap a field | Next field |
| **STEP** | Next jog step for the frequency |
| **FREQ**, or tap the frequency again | Type a frequency ([keypad](#6-typing-a-frequency-the-keypad)) |
| Tap the **OUTPUT** box | Switch the output on or off |
| **MENU**, long press | Main menu |

**Sine or square wave.** Up to 800 MHz the output is a sine wave with a
calibrated level. Above 800 MHz it is a square wave and the level is not
calibrated: the status bar says **SQUARE WAVE** in red. The lowest frequency is
10 kHz.

**Safety.** The output is **always off** when you open the generator, and after
power on. It switches off as soon as you leave the screen, so the tinySA cannot
measure its own output. To hear it, use a radio: FM 5 kHz suits a narrow-band FM
set, FM 75 kHz a broadcast radio.

---

## 10. Filter Test

*What does this filter let through?*

The tinySA Ultra has no tracking generator: it cannot send and receive at the
same time. The Filter Test therefore needs a **broadband noise source** (an
inexpensive external accessory). You measure the noise source once without the
filter (the reference), then through the filter; the difference is the
filter's response.

**Step 1: the reference**

![Filter reference](manual/10-filter-reference.png)

1. Set the frequency range with **START** and **STOP** (the keypad opens).
2. Connect the noise source to **RF**, with the cables and adapters the filter
   will use, but without the filter.
3. Press **REFERENCE** (or the jog). The tinySA measures 16 sweeps and keeps
   their mean as the reference.

**Step 2: the filter**

![Filter Test](manual/11-filter-test.png)

4. Put the filter between the cable and RF.
5. Press **MEASURE** (or the jog). The mean starts again: otherwise the sweeps
   without the filter would still be in it. After 6 sweeps the numbers appear;
   they get steadier with every sweep after that.

**What you see.** The chart shows the response in dB against the reference
(0 dB = no loss). The dashed line is 3 dB below the peak; the pass band is shaded.

| Filter | Big number | Rows |
|---|---|---|
| **BAND PASS** (both -3 dB edges in the range) | -3 dB width, centre | insertion loss, -3 dB edges, -40 dB width, shape factor (-40 dB width / -3 dB width) |
| **LOW PASS** / **HIGH PASS** (one edge in the range) | corner frequency (-3 dB) | insertion loss, -3 dB point, -40 dB point |
| **FLAT** (no edge in the range) | – | widen the range, or check that the filter is in |

**INSERTION LOSS** is the loss at the peak of the response.

**Controls**

| Control | What it does |
|---|---|
| **START** / **STOP** | Set the range (a new range needs a new reference) |
| **REFERENCE** | Measure the reference again |
| **MEASURE**, jog press | Start the mean again |
| **MENU**, long press | Main menu |

**Limits of the method**

- How deep you can see into the stop band depends on how far the noise source is
  above the tinySA's own noise floor. With simple noise sources that is often
  only 30 to 40 dB. If a -40 dB value says *outside the range*, this can be the
  reason.
- Noise is noisy: the curve is never perfectly smooth. Waiting longer after
  MEASURE makes it smoother.
- If the reference is weak (on average below -95 dBm) a red bar asks whether the
  noise source is on.

The reference is dropped when you leave the Filter Test.

---

## 11. Settings

![Settings](manual/12-settings.png)

| Line | What it does (jog press, CHANGE, or tap twice) |
|---|---|
| **Theme** | Next colour theme: ORANGE, BLUE, NIGHT (red, for the dark), DAY (white, for sunlight), PHOSPHOR (green). Quicker: in the main menu, hold the jog pressed for 3 seconds |
| **IARU region (band limits)** | Next region: 1 Europe, Africa; 2 Americas; 3 Asia, Pacific. Sets the amateur band limits (see [Band Scan](#7-band-scan)). If the band in use does not exist in the new region, Band Scan goes back to 2 m and the Transmitter Check to 20 m. |
| **Date and time** | Sets the tinySA's clock: type the date (YYYYMMDD, e.g. 20261213), OK, then the time (HHMM, e.g. 2027), OK. The clock runs on the battery while the tinySA is off; it names the files on the SD card. |
| **Ultra mode (above 800 MHz)** | Switches Ultra mode on or off. Needed above 800 MHz (900 MHz on some hardware versions). Saved in the tinySA. |
| **Self test** | Opens the [self test](#12-self-test). On the right: the result of the last run. |
| **Touch calibration** | Touch the five crosses one after the other: the four corners, then the middle. Saved in the tinySA (see below). |
| **Greeting at power on** | ON / OFF. At power on, EasySA greets you like an old computer terminal in a 1983 film. A touch or the jog skips it. |
| **SD card as USB drive** | The SD card appears as a drive on the computer (USB cable): copy the BMP and CSV files without taking the card out. Measuring stops meanwhile. Eject the drive on the computer, then touch the screen or press the jog. |
| **Install firmware from SD card** | Lists the .bin files on the card (top folder). Choose one: EasySA shows the installed and the new version and asks; **INSTALL** checks the whole file, writes it and restarts the tinySA (about 15 s). Settings and calibration are kept. Needs a battery that is not almost empty. |
| **Firmware update (DFU)** | Press once: *press again* appears. Press again: the tinySA goes into update mode for a new firmware. |
| **EasySA 0.36** | The version, and on the right the exact build. |

**BACK** or a long press returns to the main menu.

**About the touch calibration.** Touch each cross with a stylus or a fingernail,
as exactly as you can, and let go: the point counts when you lift. From the five
points EasySA works out the best fit and shows the largest error left, in
pixels. If one touch landed more than 12 pixels away from its cross, nothing is
saved and the old calibration stays: just run it again. The result is stored in
the same form as the original firmware's, so it also works there.

**About Ultra mode.** Ultra mode extends the tinySA beyond 800 MHz. The higher
you go, the less sensitive and accurate it becomes. The tinySA wiki describes
the limits.

---

![Typing the date](manual/12b-date.png) ![The SD card as a USB drive](manual/12c-usb-disk.png)

![The .bin files on the card](manual/12d-firmware-files.png) ![Install firmware?](manual/12e-firmware-ask.png)

**Firmware from the SD card.** Copy the .bin file to the card (for example with
*SD card as USB drive*), then *Install firmware from SD card*. This way you can
switch between EasySA and the original firmware without a computer, in both
directions: the original firmware has *UPDATE FIRMWARE* in its STORAGE menu. Only
firmware files with the update header can be installed this way: EasySA's, and
the original firmware from version 1.4-245 on; for older ones use DFU (section 2).
A bad file or a weak battery is found before anything is written, and the old
firmware stays. If the power fails while writing, the update mode of section 2
still works: it is built into the chip.

![The greeting at power on](manual/00-greeting.png)

## 12. Self test

The self test is the original firmware's own test: 14 checks of the receiver,
made with the tinySA's built-in calibration signal.

![Self test](manual/13-self-test-start.png)

1. Settings → **Self test**.
2. Connect **CAL** to **RF** with the short cable that came with the tinySA.
3. Press **START**.

![Self test running](manual/14-self-test-running.png)

The list shows every test: **PASS** (green), **FAIL** (red), **CRITICAL**
(orange, close to the limit), **WAITING** (not run yet), **RUNNING**.

**When a test fails** the self test stops and shows the reason next to it, and a
red bar at the bottom. Touch the screen to continue with the next test.

![Self test without cable](manual/15-self-test-no-cable.png)

If test 3 fails with *Cable connected?*, the cable between CAL and RF is
missing or loose.

![Self test passed](manual/16-self-test-done.png)

At the end the headline says how it went. If all tests passed, touch the screen
once more to finish. **AGAIN** runs it again, **BACK** returns to Settings.

The self test does not change your settings or your calibration.

---

## 13. What is kept over power off

EasySA keeps these over power off, in the same small memory the original
firmware uses to remember its last settings:

- the theme, the IARU region, whether the greeting is on, and the display turn;
- the clock (date and time) keeps running;
- Signal Check: the target frequency and the span;
- Band Scan: the band;
- Transmitter Check: the band, the external attenuator and the two limits;
- Signal Generator: frequency, level, modulation and jog step (the output always
  starts off);
- Filter Test: the frequency range.

If this memory is ever lost (for example after the battery was completely
empty), EasySA starts with its defaults. If a remembered band is no longer in the
list (after an update that changed the lists, as 0.27 did for the cellular bands),
Band Scan starts on 2 m and Transmitter Check on 20 m; choose your band once again. Ultra mode and the touch calibration are
saved in the tinySA's flash instead, together with its calibration.

---

## 14. Troubleshooting

| What you see | What to do |
|---|---|
| Files on the SD card have a wrong date | Set the clock: Settings → *Date and time*. If the battery was completely empty, the clock starts again from a wrong date. |
| *No SD card inserted* / *SD card error* | Card in, FAT32, contacts clean; take it out and in again. |
| Touches land in the wrong place | Settings → Touch calibration (five crosses). If the touch is too far off to get there, use the jog. |
| Band Scan: *This band is above 800 MHz* | Settings → Ultra mode ON. |
| Signal Check: *NO SIGNAL* | Nothing 6 dB above the noise in the span: check the frequency, widen the span, check the antenna. |
| Transmitter Check: *NO SIGNAL* | Is the transmitter keyed, on the selected band? Is the attenuator connected? |
| Transmitter Check: *INPUT TOO STRONG* | Add attenuation until AT THE RF INPUT is between -20 and -10 dBm, or run [ATT TEST](#att-test). |
| Transmitter Check: *TINYSA HARMONICS* | Add external attenuation (10 or 20 dB more), set ATT, measure again. |
| Filter Test: *Weak reference* | Is the noise source on and connected? Press REFERENCE again. |
| Filter Test: *FLAT* | No edge in the range: widen START / STOP, or check the filter is connected. |
| Self test: *Cable connected?* | Connect CAL to RF with the short cable. |
| *EasySA: stack overflow while drawing a screen* | A bug in EasySA. Switch the tinySA off and on, and please report it (see below). |
| STM32CubeProgrammer: *Operation exceeds memory limits* | Use STM32CubeProgrammer 2.20.0, or dfu-util (section 2). |
| The tinySA does not start, or the screen stays dark | Hold the jog in while switching on: update mode. Flash EasySA or your backup again. |

**Reporting a problem.** Please open an issue on
<https://github.com/AlpineRadioWaves/EasySA/issues>: what you did, what you
expected, what happened. A photo of the screen helps a lot.

---

## 15. Going back to the original firmware

EasySA does not include the original firmware's menus, its level calibration,
its file browser or loading files from the SD card. For those, install the
original firmware again: from the SD card (Settings, *Install firmware from SD
card*, section 11), or with DFU:

1. Put the tinySA in update mode (section 2, step 1).
2. Flash your backup, or the latest tinySA Ultra firmware from tinysa.org:

```
dfu-util -d 0483:df11 -a 0 -s 0x08000000:leave -D tinysa-backup.bin
```

Your calibration stays in the tinySA. You can switch between EasySA and the
original firmware as often as you like.

The USB connection works in EasySA as in the original firmware, so PC programs
that talk to the tinySA over USB can still be used.

## 16. The tinySA on the computer

### Web App

The EasySA website, <https://alpineradiowaves.github.io/EasySA/#app>, has a Web App
for Chrome and Edge (Web Serial; not Firefox or Safari). Switch the tinySA on,
connect it with USB, click **Connect** and choose it. **Demo device** shows the
Web App without a tinySA.

- **Screen Mirror**: the tinySA works on its own and is operated on the device;
  its screen is shown live (zoom 1 to 3, save as PNG, copy).
- **Spectrum**: sweeps from the computer: a band or start and stop, points, RBW,
  attenuation; live, max hold and average; a marker (click, **Peak**, **Next
  peak**); drag over the chart to zoom in; save as CSV or PNG.
- **Generator**: frequency with step keys, level with preset keys, AM or FM,
  **RF ON / RF OFF** (red while it sends; Esc switches it off).

While Spectrum or Generator have the tinySA, EasySA and EasySA Lite show *REMOTE – Controlled by remote computer*. Disconnect,
or Screen Mirror, gives it back.

**Which tinySA.** The Web App recognizes the model from the firmware (EasySA or
tinySA4: tinySA Ultra; EasySA Lite or tinySA: the small tinySA) and shows it next
to the device name, where it can be changed. If the firmware does not say, it asks.
On the **small tinySA** it uses its two connectors as EasySA Lite does: a sweep
stays within LOW (up to 350 MHz) or HIGH (240 to 960 MHz), the generator takes
LOW up to 350 MHz and HIGH above, with the levels and modulations of that model
(AM, FM narrow, FM wide).

### EasySA App

**EasySA App** (`tools/app/easysa_app.py` on GitHub) works the tinySA from a Mac or a
Windows PC: a spectrum analyzer on the computer screen, the signal generator, and the
tinySA's own screen. Install Python 3 (from python.org) and, in the Terminal or the
Command Prompt, `pip3 install pyserial pillow` (Windows: `py -m pip install pyserial
pillow`). Start it with `python3 easysa_app.py` (Windows: `py easysa_app.py`).

![EasySA App](easysa/app-spectrum.png)

- **Spectrum:** set Start / Stop or Center / Span, the points, RBW and attenuation, then
  **Run**. Live, max hold and average traces; click the plot for a marker (up to four;
  right click removes one), **Peak** and **Next peak**; the mouse wheel zooms, dragging
  over the plot zooms to that range. **CSV** and **PNG** save the sweep.
- **Generator:** frequency (145.500 or 145,500 MHz, with steps down on the left and up on the
  right), level (typed without the minus, or a key -10 ... -100 dBm), AM / FM, and the **RF** key: green *RF OFF*, red *RF ON* while it sends
  (it starts off; Escape switches it off).
- **Screen:** the tinySA works on its own, and its screen is shown live (x1, x2, x3).

While the app uses the tinySA, EasySA shows *Controlled by remote computer*. A touch on the
tinySA or the jog takes it back. When the app closes, EasySA starts again in its main
menu, with RBW and attenuation back on auto.

![REMOTE](manual/16b-remote.png)

### EasySA Screen Capture

**EasySA Screen Capture** shows the tinySA's screen live on a Mac (also on Linux and
Windows), over the USB cable. It is the file `tools/screen/easysa_screen_capture.py`
on GitHub.

![EasySA Screen Capture](easysa/screen-capture.png)

**Install once:** Python 3 from python.org (it comes with Tk), then in the Terminal
`pip3 install pyserial`. With Python from Homebrew also `brew install python-tk`.

**Start:** connect the tinySA, switch it on, then in the Terminal

```
python3 easysa_screen_capture.py
```

It finds the tinySA by itself (`--port /dev/cu.usbmodem...` names the port,
`--scale 2` makes the window twice as large).

| Key / click | What it does |
|---|---|
| **S** or **Save** | Screenshot as PNG on the Desktop |
| **R** | Read the whole screen again |
| **Space** or **Pause** | Stop / continue the picture |
| **1** / **2** | Size 1x / 2x |
| **Q** | Quit |

Quit with **Q** or the window's close button: then it tells the tinySA to stop
sending its screen. The picture follows the tinySA's own display, up to 25 times a
second. While the tinySA changes screens it may be busy for a moment: the program
waits for it. It also works with the original tinySA firmware.

## 17. Version history

| Version | What changed |
|---|---|
| **0.36** | Transmitter Check: two limits for the harmonics, below 30 MHz (-43 dBc at first) and from 30 MHz up (-60 dBc at first) |
| 0.35 | Region 1: 4 m is now 70-70.5 MHz, as in the IARU band plan (was 69.9-70.5 MHz) |
| 0.34 | Region 1: the amateur bands 8 m (40-41 MHz) and 4 m (69.9-70.5 MHz) |
| 0.33 | Menus and lists: the values on the right (433.920 MHz, 2 m, ...) in the normal text colour; brighter small text in Orange and Blue |
| 0.32 | Main menu: the jog held for 3 seconds switches to the next theme |
| 0.31 | Cellular network: 1500 MHz (1427-1518 MHz, bands 32 / 75) |
| 0.30 | *REMOTE – Controlled by remote computer* while a program uses the tinySA |
| 0.29 | Signal Generator: no ON / OFF key (tap the OUTPUT box), FREQ in place of TYPE |
| 0.28 | Band Scan: waterfall (WATERFALL / LIST key) |
| 0.27 | Cellular network: lines named by frequency (700 to 3700 MHz), the same in every region |
| 0.26 | Radio and devices: ISM and Cellular network (GSM 900, LTE / NR) as lists of their own |
| 0.25 | Band choice: LTE / NR (700 to 3500 MHz) inside Radio and devices; Custom range |
| 0.24 | *Controlled by the computer* while the EasySA App (or the tinySA-App) uses the tinySA; back in the main menu |
| 0.23 | `jog` command over USB (up, down, press) |
| 0.22 | DISPLAY ▲▼ in the main menu: the screen upside down |
| 0.21 | SD card as USB drive; Install firmware from SD card |
| 0.20 | Date and time in Settings: sets the tinySA's clock |
| 0.19 | The greeting types twice as fast |
| 0.18 | A greeting at power on (Settings: Greeting at power on) |
| 0.17 | SAVE BMP and SAVE CSV in the status bar: pictures and measurements to the SD card |
| (tool) | EasySA Screen Capture: the tinySA screen live on the computer (section 16) |
| 0.16 | Band Scan: a tap on a power value explains it (7.59e-5 mW = 0.0000759 mW) |
| 0.15 | Band Scan: the power always in mW (small values as 7.59e-5) |
| 0.14 | Band Scan shows the power next to dBm; larger text under the verdict; long headings in the main menu on two lines |
| 0.13 | ATT TEST in the Transmitter Check: tells the transmitter's harmonics from the tinySA's own |
| 0.12 | ISM 868 (was SRD 868); ISM 915 (902-928 MHz) in every region; lists up to 12 lines |
| 0.11 | Radio and device bands per IARU region |
| 0.10 | IARU region in Settings: amateur band limits per region, 1.25 m and 33 cm in Region 2; band lists sorted by frequency with exact limits |
| 0.9 | BAND first shows the three groups; BACK goes from the bands to the groups |
| 0.8 | Harmonics view: 1H in dBm, 2H to 6H in dBc; five-point touch calibration |
| 0.7 | Transmitter Check holds its values (HELD), RESET, full-screen harmonics view |
| 0.6 | Self test in Settings |
| 0.5 | Filter Test with a noise source; "by OE4JHW" in the status bar |
| 0.4 | Signal Generator |
| 0.3 | Transmitter Check |
| 0.2 | Orange theme, Band Scan, settings kept over power off, Ultra mode |
| 0.1 | First version: main menu, Signal Check, keypad, settings |

---

*EasySA is free software under the GNU General Public License v3. It is built on
the tinySA firmware by Erik Kaashoek, and its look and graphics on
NanoVNA-DipStick by HamRadioDude. Not affiliated with tinySA.org, Erik Kaashoek
or HamRadioDude. Use at your own risk.*
