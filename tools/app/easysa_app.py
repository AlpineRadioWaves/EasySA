#!/usr/bin/env python3
"""
EasySA App: the tinySA Ultra from a Mac or a Windows PC (also Linux), over USB.
For EasySA, and also for the original tinySA firmware.

    pip3 install pyserial            (and for PNG pictures of the spectrum: pip3 install pillow)
    python3 easysa_app.py            # finds the tinySA by itself
    python3 easysa_app.py --port COM5

Three tabs:
    Spectrum    sweeps from the computer: start / stop or center / span, points, RBW,
                attenuation; live, max hold and average traces; up to four markers
                (click the trace; right click removes one), peak search; zoom with the
                mouse wheel or by dragging over the plot; save as CSV or PNG.
    Generator   frequency, level, AM / FM; RF on and off (it starts off; Escape: off).
    Screen      the tinySA works on its own, and its screen is shown live.

While the app has the tinySA (Spectrum, Generator), EasySA shows "Controlled by the
computer" ("ui off"); a touch on the tinySA takes it back. Closing the app hands it
back too: EasySA starts again in its main menu.

GPL v3 or later, part of EasySA by OE4JHW: https://github.com/AlpineRadioWaves/EasySA
"""
import argparse
import os
import queue
import signal
import struct
import sys
import threading
import time
from array import array

try:
    import serial
    import serial.tools.list_ports
except ImportError:
    sys.exit("pyserial is missing. Install it with:  pip3 install pyserial")

try:
    import tkinter as tk
    from tkinter import ttk, filedialog, messagebox
except ImportError:
    sys.exit("Tk is missing. Use Python from python.org, or with Homebrew:  brew install python-tk")

PROMPT = b"ch> "
STM32_VID, STM32_PID = 0x0483, 0x5740      # the first tinySA's USB serial port
ULTRA_VID, ULTRA_PID = 0x1781, 0x0A44      # the tinySA Ultra's

# RGB565 as read from the display (big endian) -> 3 bytes RGB, for every value
_LUT = [bytes((((v >> 11) & 31) * 255 // 31, ((v >> 5) & 63) * 255 // 63, (v & 31) * 255 // 31))
        for v in range(65536)]


def find_port():
    """The tinySA's serial port, or None."""
    ports = list(serial.tools.list_ports.comports())
    for p in ports:
        if (p.vid, p.pid) in ((ULTRA_VID, ULTRA_PID), (STM32_VID, STM32_PID)):
            return p.device
    for p in ports:                         # without USB ids (some systems)
        if "usbmodem" in p.device or "ttyACM" in p.device:
            return p.device
    return None


TAGS = (b"bulk\r\n", b"fill\r\n", b"rle8\r\n", b"scrl\r\n")
ECHOES = (b"refresh", b"usage", b"version", b"HW Version", b"EasySA", b"tinySA")


def unpackbits_from(buf, pos, n):
    """PackBits from buf[pos:] until n bytes are out: (bytes, new pos), or None if buf ends first."""
    out = bytearray()
    end = len(buf)
    while len(out) < n:
        if pos >= end:
            return None
        c = buf[pos]
        if c < 128:
            if pos + 1 + c + 1 > end:
                return None
            out += buf[pos + 1:pos + c + 2]
            pos += c + 2
        elif c > 128:
            if pos + 1 >= end:
                return None
            out += bytes((buf[pos + 1],)) * (257 - c)
            pos += 2
        else:
            pos += 1
    return bytes(out[:n]), pos


class TinySA:
    """The USB shell of the tinySA, and its screen as RGB bytes (fb)."""

    def __init__(self, port):
        self.ser = serial.Serial(port, 115200, timeout=3)
        self.sync()
        version = self.command("version")
        self.version = (version.strip().splitlines() or ["tinySA"])[0]
        # the tinySA Ultra (it names its hardware version): 480 x 320, the first tinySA: 320 x 240
        self.width, self.height = (480, 320) if "HW Version" in version else (320, 240)
        self.fb = bytearray(self.width * self.height * 3)
        self.lock = threading.Lock()
        self.changed = False
        self.buf = bytearray()
        self.need_capture = False
        self.streaming = False

    def close(self):
        try:
            if self.streaming:
                self.ser.write(b"refresh off\r")     # or the tinySA keeps sending to nobody
                self.ser.flush()
                time.sleep(0.2)
            self.ser.close()
        except Exception:
            pass

    def sync(self):
        """Back to a clean prompt."""
        self.ser.write(b"refresh off\r")           # in case a last run did not end cleanly
        time.sleep(0.3)
        self.ser.reset_input_buffer()
        self.ser.write(b"\r")
        self.read_until(PROMPT)
        time.sleep(0.05)
        self.ser.reset_input_buffer()

    def read_until(self, end):
        data = self.ser.read_until(end)
        if not data.endswith(end):
            raise TimeoutError("no answer from the tinySA")
        return data

    def command(self, cmd):
        """A text command; returns its answer without the echo and the prompt."""
        self.ser.write(cmd.encode() + b"\r")
        self.read_until(b"\n")                    # the echo of the command
        return self.read_until(PROMPT)[:-len(PROMPT)].decode(errors="replace")

    # --- the picture ------------------------------------------------------------
    def put_rgb(self, x, y, w, h, rgb):
        """w * h pixels as RGB bytes at x, y."""
        W = self.width
        with self.lock:
            for r in range(h):
                o = ((y + r) * W + x) * 3
                self.fb[o:o + w * 3] = rgb[r * w * 3:(r + 1) * w * 3]
            self.changed = True

    def ppm(self):
        with self.lock:
            self.changed = False
            return b"P6 %d %d 255\n" % (self.width, self.height) + bytes(self.fb)

    @staticmethod
    def rgb_of_raw(raw):
        px = array("H", raw)
        if sys.byteorder == "little":
            px.byteswap()                          # the pixels come big endian
        return b"".join(map(_LUT.__getitem__, px))

    @staticmethod
    def palette_rgb(raw):
        pal = array("H", raw)
        if sys.byteorder == "little":
            pal.byteswap()
        return [_LUT[v] for v in pal] + [b"\0\0\0"] * (256 - len(pal))

    # --- polling: "capture" again and again ----------------------------------
    def capture(self):
        # the raw screen: exact colours (the packed "capture rle" may round the colours of
        # smooth text to its palette, which looks blurred)
        self.ser.write(b"capture\r")
        self.read_until(b"\n")                    # the echo
        data = bytearray()
        start = time.time()
        while True:
            used = self.parse_capture(data, 0)
            if used is not None:
                break
            more = self.ser.read(max(1, self.ser.in_waiting))
            if not more:
                # the tinySA sends its screen after the sweep it is doing: in a slow
                # scan that can take many seconds
                if not data and time.time() - start < 30:
                    continue
                raise TimeoutError("the screen came incomplete")
            data += more
        if PROMPT not in data[used:]:             # the prompt may have come with the last part
            self.read_until(PROMPT)

    def parse_capture(self, b, p):
        """A whole screen from b[p:] ("BM" RLE8 or raw): the bytes used, or None if incomplete."""
        W, H = self.width, self.height
        if len(b) - p < 2:
            return None
        if b[p:p + 2] == b"BM":
            if len(b) - p < 10:
                return None
            width, height, bpp, comp, psize = struct.unpack_from("<HHBBH", b, p + 2)
            if (width, height) != (W, H) or bpp != 8 or comp != 1:
                raise ValueError("unknown capture format")
            q = p + 10
            if len(b) - q < psize:
                return None
            pal = self.palette_rgb(bytes(b[q:q + psize]))
            q += psize
            rows = []
            for _ in range(H):
                if len(b) - q < 2:
                    return None
                (size,) = struct.unpack_from("<H", b, q)
                if len(b) - q - 2 < size:
                    return None
                got = unpackbits_from(b, q + 2, W)
                if got is None:
                    return None
                rows.append(b"".join(map(pal.__getitem__, got[0])))
                q += 2 + size
            self.put_rgb(0, 0, W, H, b"".join(rows))
            return q - p
        n = W * H * 2                               # raw
        if len(b) - p < n:
            return None
        self.put_rgb(0, 0, W, H, self.rgb_of_raw(bytes(b[p:p + n])))
        return n

    # --- streaming: "refresh" ------------------------------------------------
    def start_stream(self):
        """Whole screen once, then the tinySA sends what it draws."""
        self.capture()
        self.ser.write(b"refresh rle\r")
        time.sleep(0.3)
        first = self.ser.read(self.ser.in_waiting)
        if b"usage" in first:                     # the original firmware: no "rle"
            self.ser.write(b"refresh on\r")
        self.buf += first
        self.streaming = True
        self.ser.timeout = 0.05                   # short waits keep the window and the keys quick

    def request_capture(self):
        self.ser.write(b"capture\r")

    def poll_stream(self):
        """Reads what came and draws it."""
        more = self.ser.read(max(1, self.ser.in_waiting))
        if more:
            self.buf += more
            self.parse_stream()

    def parse_stream(self):
        b = self.buf
        W, H = self.width, self.height
        p = 0
        while len(b) - p >= 4:
            if b[p:p + 4] == PROMPT:
                p += 4
                continue
            head = bytes(b[p:p + 6])
            if head in TAGS:
                if len(b) - p < 16:
                    break
                x, y, w, h = struct.unpack_from("<hhhh", b, p + 6)
                if not (0 <= x and 0 <= y and 0 < w and 0 < h and x + w <= W and y + h <= H):
                    p += 1                          # not a real record: look further
                    self.need_capture = True
                    continue
                q = p + 14
                if head == b"bulk\r\n":
                    n = w * h * 2
                    if len(b) - q < n:
                        break
                    self.put_rgb(x, y, w, h, self.rgb_of_raw(bytes(b[q:q + n])))
                    p = q + n
                elif head == b"fill\r\n":
                    rgb = self.rgb_of_raw(bytes(b[q:q + 2]))
                    self.put_rgb(x, y, w, h, rgb * (w * h))
                    p = q + 2
                elif head == b"scrl\r\n":
                    (dy,) = struct.unpack_from("<h", b, q)
                    self.scroll(x, y, w, h, dy)
                    p = q + 2
                else:                               # rle8: palette, one PackBits stream
                    (psize,) = struct.unpack_from("<H", b, q)
                    if len(b) - q - 2 < psize:
                        break
                    pal = self.palette_rgb(bytes(b[q + 2:q + 2 + psize]))
                    got = unpackbits_from(b, q + 2 + psize, w * h)
                    if got is None:
                        break
                    self.put_rgb(x, y, w, h, b"".join(map(pal.__getitem__, got[0])))
                    p = got[1]
                continue
            if head.startswith(b"captur"):          # the echo of "capture", then a screen
                e = b.find(b"\n", p)
                if e < 0:
                    break
                used = self.parse_capture(b, e + 1)
                if used is None:
                    break
                p = e + 1 + used
                self.need_capture = False
                continue
            # text (the echo of a command) or something lost: on to the next record
            e = b.find(b"\n", p)
            if e >= 0 and e - p < 80 and bytes(b[p:e]).lstrip().startswith(ECHOES):
                p = e + 1
                continue
            nxt = [k for k in (b.find(t, p + 1) for t in TAGS + (PROMPT, b"capture")) if k >= 0]
            if not nxt:
                if len(b) - p > 64:
                    p = len(b) - 8
                    self.need_capture = True
                break
            p = min(nxt)
            self.need_capture = True
        del b[:p]

    def scroll(self, x, y, w, h, dy):
        W = self.width
        with self.lock:
            for r in range(y + h - 1, y + dy - 1, -1):
                d = (r * W + x) * 3
                s = ((r - dy) * W + x) * 3
                self.fb[d:d + w * 3] = self.fb[s:s + w * 3]
            self.changed = True


# =============================================================================
# The tinySA as the app uses it: commands, sweeps (scanraw), the screen
# =============================================================================
class Device(TinySA):
    """A tinySA: text commands, a sweep as numbers, and its screen (from TinySA)."""

    def __init__(self, port):
        super().__init__(port)
        self.ultra = self.width == 480
        self.easysa = self.version.startswith("EasySA")
        self.zero = 174 if self.ultra else 128     # scanraw: dBm = value / 32 - zero
        self.max_mhz = 6000 if self.ultra else 960

    def stop_stream(self):
        """No more screen parts: back to plain commands."""
        if not self.streaming:
            return
        self.ser.write(b"refresh off\r")
        time.sleep(0.3)
        self.ser.reset_input_buffer()
        self.streaming = False
        self.buf = bytearray()
        self.ser.timeout = 3
        self.ser.write(b"\r")
        try:
            self.read_until(PROMPT)
        except TimeoutError:
            pass

    def sweep(self, start, stop, points, progress=None):
        """One sweep from start to stop Hz: the levels in dBm (scanraw). progress(levels) is
        called with the points so far, now and then."""
        self.ser.write(f"scanraw {int(start)} {int(stop)} {int(points)}\r".encode())
        self.read_until(b"\n")                     # the echo
        data = bytearray()
        levels = []
        t_end = time.time() + 120
        last = time.time()
        old_timeout = self.ser.timeout
        self.ser.timeout = 0.05
        try:
            while True:
                more = self.ser.read(max(1, self.ser.in_waiting))
                data += more
                if not data:
                    if time.time() > t_end:
                        raise TimeoutError("the sweep did not come")
                    continue
                if data[0:1] != b"{":
                    k = data.find(b"{")
                    if k < 0:
                        data.clear()
                        continue
                    del data[:k]
                # complete points: "x" + 2 bytes, signed little endian, 1/32 dB
                n = (len(data) - 1) // 3
                for i in range(len(levels), n):
                    o = 1 + 3 * i
                    if data[o] != 0x78:            # "x"
                        break
                    v = data[o + 1] | data[o + 2] << 8
                    if v >= 32768:
                        v -= 65536
                    levels.append(v / 32.0 - self.zero)
                end = 1 + 3 * len(levels)
                if len(data) > end and data[end] == 0x7d:   # "}"
                    rest = bytes(data[end + 1:])
                    if PROMPT not in rest:
                        self.ser.timeout = 3
                        self.read_until(PROMPT)
                    return levels
                if progress and time.time() - last > 0.15:
                    progress(levels)
                    last = time.time()
                if time.time() > t_end:
                    raise TimeoutError("the sweep did not end")
        finally:
            self.ser.timeout = old_timeout


# =============================================================================
# The worker: owns the serial port; the window gives it jobs
# =============================================================================
class Worker(threading.Thread):
    def __init__(self, app, port):
        super().__init__(daemon=True)
        self.app, self.port_arg = app, port
        self.jobs = queue.Queue()
        self.dev = None
        self.mode = "spectrum"                     # spectrum, generator, screen
        self.running = True                        # the program
        self.scanning = False                      # spectrum: sweep again and again
        self.single = False
        self.cfg = (88e6, 108e6, 450)

    def do(self, fn):
        """Run fn(device) in this thread, between sweeps."""
        self.jobs.put(fn)

    def connect(self):
        port = self.port_arg or find_port()
        if not port:
            self.app.post_status("No tinySA found: connect it over USB and switch it on")
            time.sleep(1.5)
            return
        dev = Device(port)
        # the program takes over: EasySA shows "Controlled by the computer"
        for c in ("pause", "ui off"):
            try:
                dev.command(c)
            except TimeoutError:
                pass
        self.dev = dev
        self.app.post(lambda: self.app.connected(dev))
        self.enter(self.mode)

    def enter(self, mode):
        """Leave the mode in use, enter mode."""
        d = self.dev
        old = getattr(self, "_entered", None)
        if old == "screen":
            d.stop_stream()
            d.command("ui off")
            d.command("pause")
        if old == "generator" and mode != "generator":
            d.command("output off")
            d.command("mode input")
        self._entered = mode
        self.mode = mode
        if mode == "generator":
            d.command("mode output")
            d.command("output off")
            self.app.post(self.app.gen_send_all)
        elif mode == "screen":
            d.command("ui on")                     # the tinySA itself, shown live
            d.start_stream()
        else:
            d.command("mode input")

    def run(self):
        while self.running:
            try:
                if self.dev is None:
                    self.connect()
                    continue
                while not self.jobs.empty():
                    self.jobs.get()(self.dev)
                if self.mode == "spectrum" and (self.scanning or self.single):
                    start, stop, points = self.cfg
                    t0 = time.time()
                    lv = self.dev.sweep(start, stop, points,
                                        lambda l: self.app.post(lambda l=list(l): self.app.partial(l)))
                    dt = time.time() - t0
                    self.single = False
                    if len(lv) == points:
                        self.app.post(lambda lv=lv, c=self.cfg, dt=dt: self.app.sweep_done(c, lv, dt))
                elif self.mode == "screen":
                    if self.dev.need_capture:
                        self.dev.need_capture = False
                        self.dev.request_capture()
                    self.dev.poll_stream()
                else:
                    time.sleep(0.03)
            except TimeoutError:
                self.app.post_status("The tinySA is busy, waiting ...")
                try:
                    self.dev.ser.reset_input_buffer()
                except Exception:
                    pass
            except (OSError, serial.SerialException, ValueError) as e:
                if self.dev:
                    self.dev.close()
                self.dev = None
                self._entered = None
                self.app.post(self.app.disconnected)
                self.app.post_status(f"Connection lost ({e}): trying again ...")
                time.sleep(1.5)
        self.leave()

    def leave(self):
        """Hand the tinySA back: as it was, EasySA in its main menu."""
        d = self.dev
        if not d:
            return
        try:
            d.stop_stream()
            for c in ("output off", "mode input", "rbw auto", "attenuate auto", "resume", "ui on"):
                d.command(c)
        except Exception:
            pass
        d.close()


# =============================================================================
# The window
# =============================================================================
ORANGE = "#ff8c1a"
BG, GRID, TXT = "#101010", "#3a3a3a", "#d0d0d0"
COLORS = {"live": "#ffd400", "max": "#ff5a36", "avg": "#36c3ff"}
RBW_CHOICES = ["auto", "1", "3", "10", "30", "100", "300", "850"]
ATT_CHOICES = ["auto", "0", "10", "20", "30"]
POINT_CHOICES = ["101", "201", "290", "450", "1001", "2001", "5001"]


RF_ON, RF_OFF = "#d32f2f", "#2e8b3a"               # the generator's RF key: red sends, green is off


def num(text):
    """A number as typed: 145.500 or 145,500"""
    return float(text.strip().replace(",", "."))


def fmt_gen(hz):
    """MHz with the kHz after the point: 145.500, or down to Hz: 145.500250"""
    hz = round(hz)
    return f"{hz / 1e6:.3f}" if hz % 1000 == 0 else f"{hz / 1e6:.6f}"


def fmt_mhz(hz):
    return f"{hz / 1e6:.6f}".rstrip("0").rstrip(".")


def fmt_freq(hz):
    if hz >= 1e9:
        return f"{hz / 1e9:.6f} GHz"
    if hz >= 1e6:
        return f"{hz / 1e6:.6f} MHz"
    return f"{hz / 1e3:.3f} kHz"


class App:
    def __init__(self, root, port):
        self.root = root
        self.dev = None
        root.title("EasySA App")
        root.minsize(980, 760)
        root.geometry("1180x800")
        self.status = tk.StringVar(value="Looking for the tinySA ...")
        self.devinfo = tk.StringVar(value="not connected")

        top = ttk.Frame(root)
        top.pack(side=tk.TOP, fill=tk.X)
        ttk.Label(top, textvariable=self.devinfo).pack(side=tk.LEFT, padx=8, pady=4)
        ttk.Label(root, textvariable=self.status, anchor="w").pack(side=tk.BOTTOM, fill=tk.X, padx=8)

        self.tabs = ttk.Notebook(root)
        self.tabs.pack(side=tk.TOP, fill=tk.BOTH, expand=True)
        self.build_spectrum()
        self.build_generator()
        self.build_screen()
        self.tabs.bind("<<NotebookTabChanged>>", self.tab_changed)

        self.worker = Worker(self, port)
        self.worker.start()
        root.protocol("WM_DELETE_WINDOW", self.quit)
        root.after(40, self.tick)

    # --- from the worker thread -----------------------------------------------
    def post(self, fn):
        try:
            self.root.after(0, fn)
        except RuntimeError:
            pass

    def post_status(self, text):
        self.post(lambda: self.status.set(text))

    def connected(self, dev):
        self.dev = dev
        kind = "EasySA" if dev.easysa else "original firmware"
        self.devinfo.set(f"{dev.version}  ({kind})  on {dev.ser.port}")
        self.status.set("Connected. The tinySA shows: Controlled by the computer.")
        self.max_mhz = dev.max_mhz

    def disconnected(self):
        self.dev = None
        self.devinfo.set("not connected")
        self.set_run(False)

    # =========================================================================
    # Spectrum
    # =========================================================================
    def build_spectrum(self):
        f = ttk.Frame(self.tabs)
        self.tabs.add(f, text="  Spectrum  ")
        side = ttk.Frame(f, padding=6)
        side.pack(side=tk.RIGHT, fill=tk.Y)
        self.plot = tk.Canvas(f, bg=BG, highlightthickness=0, width=760, height=460, cursor="crosshair")
        self.plot.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)

        def row(label, var, width=11, choices=None, cmd=None):
            r = ttk.Frame(side)
            r.pack(fill=tk.X, pady=1)
            ttk.Label(r, text=label, width=10).pack(side=tk.LEFT)
            if choices:
                w = ttk.Combobox(r, textvariable=var, values=choices, width=width - 2, state="readonly")
                if cmd:
                    w.bind("<<ComboboxSelected>>", lambda e: cmd())
            else:
                w = ttk.Entry(r, textvariable=var, width=width)
                if cmd:
                    w.bind("<Return>", lambda e: cmd())
                    w.bind("<FocusOut>", lambda e: cmd())
            w.pack(side=tk.LEFT)
            return w

        ttk.Label(side, text="FREQUENCY (MHz)", foreground=ORANGE).pack(anchor="w")
        self.v_start, self.v_stop = tk.StringVar(value="88"), tk.StringVar(value="108")
        self.v_center, self.v_span = tk.StringVar(value="98"), tk.StringVar(value="20")
        row("Start", self.v_start, cmd=lambda: self.range_from("startstop"))
        row("Stop", self.v_stop, cmd=lambda: self.range_from("startstop"))
        row("Center", self.v_center, cmd=lambda: self.range_from("centerspan"))
        row("Span", self.v_span, cmd=lambda: self.range_from("centerspan"))
        self.v_points = tk.StringVar(value="450")
        row("Points", self.v_points, choices=POINT_CHOICES, cmd=lambda: self.range_from("startstop"))

        ttk.Label(side, text="RECEIVER", foreground=ORANGE).pack(anchor="w", pady=(8, 0))
        self.v_rbw, self.v_att = tk.StringVar(value="auto"), tk.StringVar(value="auto")
        row("RBW (kHz)", self.v_rbw, choices=RBW_CHOICES, cmd=self.send_receiver)
        row("Atten. (dB)", self.v_att, choices=ATT_CHOICES, cmd=self.send_receiver)

        ttk.Label(side, text="SWEEP", foreground=ORANGE).pack(anchor="w", pady=(8, 0))
        r = ttk.Frame(side)
        r.pack(fill=tk.X)
        self.run_btn = ttk.Button(r, text="Run", command=self.toggle_run)
        self.run_btn.pack(side=tk.LEFT, expand=True, fill=tk.X)
        ttk.Button(r, text="Single", command=self.single).pack(side=tk.LEFT, expand=True, fill=tk.X)

        ttk.Label(side, text="TRACES", foreground=ORANGE).pack(anchor="w", pady=(8, 0))
        self.v_live, self.v_max, self.v_avg = tk.BooleanVar(value=True), tk.BooleanVar(), tk.BooleanVar()
        r = ttk.Frame(side)
        r.pack(fill=tk.X)
        ttk.Checkbutton(r, text="Live", variable=self.v_live, command=self.draw).pack(side=tk.LEFT)
        ttk.Checkbutton(r, text="Max hold", variable=self.v_max, command=self.draw).pack(side=tk.LEFT)
        r = ttk.Frame(side)
        r.pack(fill=tk.X)
        ttk.Checkbutton(r, text="Average", variable=self.v_avg, command=self.draw).pack(side=tk.LEFT)
        self.v_avg_n = tk.StringVar(value="8")
        ttk.Combobox(r, textvariable=self.v_avg_n, values=["2", "4", "8", "16", "32"], width=4,
                     state="readonly").pack(side=tk.LEFT, padx=4)
        ttk.Button(side, text="Clear max / average", command=self.clear_traces).pack(fill=tk.X, pady=2)

        ttk.Label(side, text="LEVEL AXIS (dBm)", foreground=ORANGE).pack(anchor="w", pady=(8, 0))
        self.v_ref, self.v_div = tk.StringVar(value="-10"), tk.StringVar(value="10")
        row("Top", self.v_ref, cmd=self.draw)
        row("dB / div", self.v_div, cmd=self.draw)
        ttk.Button(side, text="Auto", command=self.auto_scale).pack(fill=tk.X, pady=2)

        ttk.Label(side, text="MARKERS", foreground=ORANGE).pack(anchor="w", pady=(8, 0))
        r = ttk.Frame(side)
        r.pack(fill=tk.X)
        ttk.Button(r, text="Peak", command=self.marker_peak).pack(side=tk.LEFT, expand=True, fill=tk.X)
        ttk.Button(r, text="Next peak", command=self.marker_next).pack(side=tk.LEFT, expand=True, fill=tk.X)
        ttk.Button(side, text="Remove markers", command=self.markers_clear).pack(fill=tk.X, pady=2)
        self.mk_text = tk.StringVar(value="Click the trace to set a marker.")
        ttk.Label(side, textvariable=self.mk_text, justify=tk.LEFT, font=("Courier", 10)).pack(anchor="w")

        ttk.Label(side, text="SAVE", foreground=ORANGE).pack(anchor="w", pady=(8, 0))
        r = ttk.Frame(side)
        r.pack(fill=tk.X)
        ttk.Button(r, text="CSV", command=self.save_csv).pack(side=tk.LEFT, expand=True, fill=tk.X)
        ttk.Button(r, text="PNG", command=self.save_png).pack(side=tk.LEFT, expand=True, fill=tk.X)

        self.readout = tk.StringVar(value="")
        ttk.Label(side, textvariable=self.readout, font=("Courier", 10)).pack(anchor="w", pady=(8, 0))

        # data
        self.freqs, self.live, self.maxh, self.avg = [], [], [], []
        self.avg_count = 0
        self.markers = []                          # indexes into the trace
        self.partial_levels = None
        self.sweep_time = 0
        self.max_mhz = 6000
        self.drag = None
        self.plot.bind("<Configure>", lambda e: self.draw())
        self.plot.bind("<ButtonPress-1>", self.plot_press)
        self.plot.bind("<B1-Motion>", self.plot_motion)
        self.plot.bind("<ButtonRelease-1>", self.plot_release)
        self.plot.bind("<Button-3>", self.plot_right)
        self.plot.bind("<Button-2>", self.plot_right)          # Mac: right click
        self.plot.bind("<Motion>", self.plot_hover)
        self.plot.bind("<MouseWheel>", self.plot_wheel)
        self.plot.bind("<Button-4>", lambda e: self.zoom_at(e.x, 0.8))
        self.plot.bind("<Button-5>", lambda e: self.zoom_at(e.x, 1.25))

    # the range ---------------------------------------------------------------
    def range_from(self, which):
        try:
            if which == "startstop":
                a, b = num(self.v_start.get()), num(self.v_stop.get())
            else:
                c, s = num(self.v_center.get()), num(self.v_span.get())
                a, b = c - s / 2, c + s / 2
            pts = int(self.v_points.get())
        except ValueError:
            self.status.set("Not a number")
            return
        self.set_range(a * 1e6, b * 1e6, pts)

    def set_range(self, start, stop, points=None):
        start = max(0.0, start)
        stop = min(self.max_mhz * 1e6, stop)
        if stop <= start:
            stop = start + 1000
        points = points or self.worker.cfg[2]
        self.v_start.set(fmt_mhz(start))
        self.v_stop.set(fmt_mhz(stop))
        self.v_center.set(fmt_mhz((start + stop) / 2))
        self.v_span.set(fmt_mhz(stop - start))
        if (start, stop, points) != self.worker.cfg:
            self.worker.cfg = (start, stop, points)
            self.clear_traces()
            self.markers = []
        if self.dev and self.dev.ultra and stop > 800e6 and self.dev.easysa:
            self.status.set("Above 800 MHz: switch on Ultra mode in EasySA's Settings")

    def send_receiver(self):
        rbw, att = self.v_rbw.get(), self.v_att.get()
        self.worker.do(lambda d: (d.command(f"rbw {rbw}"), d.command(f"attenuate {att}")))
        self.clear_traces()

    def toggle_run(self):
        self.set_run(not self.worker.scanning)

    def set_run(self, on):
        if on and not self.dev:
            return
        if on:
            self.range_from("startstop")
        self.worker.scanning = on
        self.run_btn.configure(text="Stop" if on else "Run")

    def single(self):
        if self.dev:
            self.range_from("startstop")
            self.worker.single = True

    # the data --------------------------------------------------------------
    def freqs_for(self, cfg):
        start, stop, points = cfg
        step = (stop - start) / points             # as the tinySA does it
        return [start + step * i for i in range(points)]

    def partial(self, levels):
        self.partial_levels = levels
        self.draw()

    def sweep_done(self, cfg, levels, dt):
        if cfg != self.worker.cfg:
            return                                 # an old range
        self.partial_levels = None
        self.freqs = self.freqs_for(cfg)
        self.live = levels
        if len(self.maxh) != len(levels):
            self.maxh, self.avg, self.avg_count = list(levels), list(levels), 1
        else:
            self.maxh = [max(a, b) for a, b in zip(self.maxh, levels)]
            n = int(self.v_avg_n.get())
            self.avg_count = min(self.avg_count + 1, n)
            k = 1.0 / self.avg_count
            self.avg = [a + (b - a) * k for a, b in zip(self.avg, levels)]
        self.sweep_time = dt
        self.status.set(f"Sweep {dt:.2f} s, {len(levels) / max(dt, 1e-3):.0f} points/s")
        self.draw()

    def clear_traces(self):
        self.maxh, self.avg, self.avg_count = [], [], 0
        self.draw()

    def shown(self):
        """The trace markers and the saved files use: average, max hold or live."""
        if self.v_avg.get() and self.avg:
            return self.avg, "Average"
        if self.v_max.get() and self.maxh:
            return self.maxh, "Max hold"
        return self.live, "Live"

    # the plot --------------------------------------------------------------
    def geometry(self):
        w, h = max(self.plot.winfo_width(), 200), max(self.plot.winfo_height(), 150)
        return 60, 14, w - 16, h - 34              # x0, y0, x1, y1

    def y_of(self, dbm, y0, y1):
        try:
            top, div = num(self.v_ref.get()), num(self.v_div.get())
        except ValueError:
            top, div = -10.0, 10.0
        div = div if div > 0 else 10.0
        return y0 + (top - dbm) / (div * 10) * (y1 - y0)

    def x_of_index(self, i, n, x0, x1):
        return x0 + (x1 - x0) * i / max(n - 1, 1)

    def draw(self):
        c = self.plot
        c.delete("all")
        x0, y0, x1, y1 = self.geometry()
        start, stop, points = self.worker.cfg
        try:
            top, div = num(self.v_ref.get()), num(self.v_div.get())
        except ValueError:
            top, div = -10.0, 10.0
        for k in range(11):
            x = x0 + (x1 - x0) * k / 10
            y = y0 + (y1 - y0) * k / 10
            c.create_line(x, y0, x, y1, fill=GRID)
            c.create_line(x0, y, x1, y, fill=GRID)
            c.create_text(x0 - 6, y, text=f"{top - div * k:g}", fill=TXT, anchor="e", font=("Helvetica", 9))
        for k in (0, 5, 10):
            f = start + (stop - start) * k / 10
            anchor = "nw" if k == 0 else "ne" if k == 10 else "n"
            c.create_text(x0 + (x1 - x0) * k / 10, y1 + 4, text=fmt_freq(f), fill=TXT, anchor=anchor,
                          font=("Helvetica", 9))
        c.create_text(x0, y0 - 2, text="dBm", fill=TXT, anchor="sw", font=("Helvetica", 9))

        def line(levels, color, n=None):
            n = n or len(levels)
            if len(levels) < 2:
                return
            pts = []
            for i, v in enumerate(levels):
                pts += [self.x_of_index(i, n, x0, x1), min(max(self.y_of(v, y0, y1), y0), y1)]
            c.create_line(*pts, fill=color, width=1)

        if self.v_max.get():
            line(self.maxh, COLORS["max"])
        if self.v_avg.get():
            line(self.avg, COLORS["avg"])
        if self.v_live.get():
            if self.partial_levels:
                line(self.partial_levels, COLORS["live"], points)
            else:
                line(self.live, COLORS["live"])
        # markers
        tr, _ = self.shown()
        lines = []
        for m, i in enumerate(self.markers):
            if i >= len(tr):
                continue
            x = self.x_of_index(i, len(tr), x0, x1)
            y = min(max(self.y_of(tr[i], y0, y1), y0), y1)
            c.create_polygon(x - 6, y - 14, x + 6, y - 14, x, y - 3, fill=ORANGE, outline="")
            c.create_text(x, y - 22, text=str(m + 1), fill=ORANGE, font=("Helvetica", 10, "bold"))
            d = f"  Δ{tr[i] - tr[self.markers[0]]:+.1f} dB" if m else ""
            lines.append(f"M{m + 1} {self.freqs[i] / 1e6:11.6f} MHz {tr[i]:7.1f} dBm{d}")
        self.mk_text.set("\n".join(lines) if lines else "Click the trace to set a marker.")
        if self.drag and self.drag[2]:
            c.create_rectangle(min(self.drag[0], self.drag[2]), y0, max(self.drag[0], self.drag[2]), y1,
                               outline=ORANGE, dash=(3, 3))

    def auto_scale(self):
        tr, _ = self.shown()
        if not tr:
            return
        hi, lo = max(tr), min(tr)
        div = 10 if hi - lo > 60 else 5 if hi - lo > 25 else 2
        top = (int(hi // div) + 2) * div
        self.v_ref.set(f"{top:g}")
        self.v_div.set(f"{div:g}")
        self.draw()

    def index_at(self, x):
        x0, y0, x1, y1 = self.geometry()
        n = len(self.freqs)
        if n < 2:
            return None
        return min(max(int(round((x - x0) / (x1 - x0) * (n - 1))), 0), n - 1)

    def freq_at(self, x):
        x0, y0, x1, y1 = self.geometry()
        start, stop, _ = self.worker.cfg
        return start + (stop - start) * min(max((x - x0) / (x1 - x0), 0), 1)

    def plot_press(self, e):
        self.drag = [e.x, e.y, None]

    def plot_motion(self, e):
        if self.drag and abs(e.x - self.drag[0]) > 6:
            self.drag[2] = e.x
            self.draw()

    def plot_release(self, e):
        d, self.drag = self.drag, None
        if d and d[2] is not None and abs(d[2] - d[0]) > 6:      # a drag: zoom to it
            a, b = sorted((self.freq_at(d[0]), self.freq_at(d[2])))
            self.set_range(a, b)
            return
        i = self.index_at(e.x)                     # a click: a marker there (a near one moves)
        if i is None:
            return
        n = len(self.freqs)
        for m, j in enumerate(self.markers):
            if abs(j - i) < n / 60:
                self.markers[m] = i
                break
        else:
            if len(self.markers) < 4:
                self.markers.append(i)
            else:
                self.markers[-1] = i
        self.draw()

    def plot_right(self, e):
        i = self.index_at(e.x)
        if i is None or not self.markers:
            return
        m = min(range(len(self.markers)), key=lambda k: abs(self.markers[k] - i))
        del self.markers[m]
        self.draw()

    def plot_hover(self, e):
        x0, y0, x1, y1 = self.geometry()
        if not (x0 <= e.x <= x1 and y0 <= e.y <= y1):
            self.readout.set("")
            return
        try:
            top, div = num(self.v_ref.get()), num(self.v_div.get())
        except ValueError:
            return
        dbm = top - (e.y - y0) / (y1 - y0) * div * 10
        self.readout.set(f"{self.freq_at(e.x) / 1e6:.6f} MHz\n{dbm:.1f} dBm")

    def plot_wheel(self, e):
        self.zoom_at(e.x, 0.8 if e.delta > 0 else 1.25)

    def zoom_at(self, x, k):
        f = self.freq_at(x)
        start, stop, _ = self.worker.cfg
        self.set_range(f - (f - start) * k, f + (stop - f) * k)

    def marker_peak(self):
        tr, _ = self.shown()
        if not tr:
            return
        i = max(range(len(tr)), key=tr.__getitem__)
        if self.markers:
            self.markers[0] = i
        else:
            self.markers.append(i)
        self.draw()

    def marker_next(self):
        """The next lower peak: a point higher than its neighbours, not near a marker."""
        tr, _ = self.shown()
        n = len(tr)
        if n < 3:
            return
        near = max(3, n // 60)
        peaks = [i for i in range(1, n - 1) if tr[i] >= tr[i - 1] and tr[i] >= tr[i + 1]
                 and all(abs(i - j) > near for j in self.markers)]
        if not peaks:
            return
        i = max(peaks, key=tr.__getitem__)
        if len(self.markers) < 4:
            self.markers.append(i)
        else:
            self.markers[-1] = i
        self.draw()

    def markers_clear(self):
        self.markers = []
        self.draw()

    # saving ------------------------------------------------------------------
    def save_csv(self):
        if not self.live:
            return
        path = filedialog.asksaveasfilename(defaultextension=".csv", initialfile=time.strftime(
            "EasySA-%Y%m%d-%H%M%S.csv"), filetypes=[("CSV", "*.csv")])
        if not path:
            return
        cols = [("Live (dBm)", self.live)]
        if self.maxh:
            cols.append(("Max hold (dBm)", self.maxh))
        if self.avg:
            cols.append(("Average (dBm)", self.avg))
        with open(path, "w", newline="") as fh:
            fh.write("Frequency (Hz)," + ",".join(c[0] for c in cols) + "\n")
            for i, f in enumerate(self.freqs):
                fh.write(f"{f:.0f}," + ",".join(f"{c[1][i]:.2f}" for c in cols) + "\n")
        self.status.set(f"Saved: {path}")

    def save_png(self):
        try:
            from PIL import Image, ImageDraw
        except ImportError:
            messagebox.showinfo("EasySA App", "Saving a PNG needs Pillow:\n\npip3 install pillow")
            return
        if not self.live:
            return
        path = filedialog.asksaveasfilename(defaultextension=".png", initialfile=time.strftime(
            "EasySA-%Y%m%d-%H%M%S.png"), filetypes=[("PNG", "*.png")])
        if not path:
            return
        W, H = 1000, 600
        x0, y0, x1, y1 = 70, 40, W - 20, H - 40
        im = Image.new("RGB", (W, H), BG)
        g = ImageDraw.Draw(im)
        try:
            top, div = num(self.v_ref.get()), num(self.v_div.get())
        except ValueError:
            top, div = -10.0, 10.0
        start, stop, _ = self.worker.cfg
        for k in range(11):
            x = x0 + (x1 - x0) * k / 10
            y = y0 + (y1 - y0) * k / 10
            g.line([(x, y0), (x, y1)], fill=GRID)
            g.line([(x0, y), (x1, y)], fill=GRID)
            g.text((8, y - 6), f"{top - div * k:g}", fill=TXT)
        for k in (0, 5, 10):
            f = start + (stop - start) * k / 10
            g.text((x0 + (x1 - x0) * k / 10 - (0 if k == 0 else 60 if k == 5 else 120), y1 + 8), fmt_freq(f), fill=TXT)
        g.text((x0, 12), f"EasySA App  {self.devinfo.get()}  {time.strftime('%Y-%m-%d %H:%M')}  RBW {self.v_rbw.get()}",
               fill=TXT)

        def yv(v):
            return min(max(y0 + (top - v) / (div * 10) * (y1 - y0), y0), y1)

        for show, tr, col in ((self.v_max.get(), self.maxh, COLORS["max"]),
                              (self.v_avg.get(), self.avg, COLORS["avg"]),
                              (self.v_live.get(), self.live, COLORS["live"])):
            if show and len(tr) > 1:
                n = len(tr)
                g.line([(x0 + (x1 - x0) * i / (n - 1), yv(v)) for i, v in enumerate(tr)], fill=col, width=1)
        tr, _ = self.shown()
        for m, i in enumerate(self.markers):
            x = x0 + (x1 - x0) * i / max(len(tr) - 1, 1)
            y = yv(tr[i])
            g.polygon([(x - 6, y - 14), (x + 6, y - 14), (x, y - 3)], fill=ORANGE)
            g.text((x + 8, y - 20), f"M{m + 1} {self.freqs[i] / 1e6:.6f} MHz {tr[i]:.1f} dBm", fill=ORANGE)
        im.save(path)
        self.status.set(f"Saved: {path}")

    # =========================================================================
    # Generator
    # =========================================================================
    def build_generator(self):
        f = ttk.Frame(self.tabs, padding=16)
        self.tabs.add(f, text="  Generator  ")
        ttk.Label(f, text="The signal comes from the CAL port. It always starts switched off.").grid(
            row=0, column=0, columnspan=6, sticky="w", pady=(0, 12))
        self.g_freq, self.g_level = tk.StringVar(value="100.000"), tk.StringVar(value="-30")
        ttk.Label(f, text="Frequency (MHz)").grid(row=1, column=0, sticky="w")
        e = ttk.Entry(f, textvariable=self.g_freq, width=14, font=("Helvetica", 16))
        e.grid(row=1, column=1, sticky="w")
        e.bind("<Return>", lambda ev: self.gen_step(0))
        e.bind("<FocusOut>", lambda ev: self.gen_step(0))
        e.bind("<MouseWheel>", lambda ev: self.gen_step(1e3 if ev.delta > 0 else -1e3))
        # the steps: down on the left, up on the right
        steps = ttk.Frame(f)
        steps.grid(row=2, column=1, sticky="w", pady=(4, 8))
        for r, (lab, hz) in enumerate((("1 MHz", 1e6), ("100 kHz", 1e5), ("10 kHz", 1e4), ("1 kHz", 1e3))):
            ttk.Button(steps, text="- " + lab, width=10, command=lambda hz=hz: self.gen_step(-hz)).grid(
                row=r, column=0, padx=2, pady=1)
            ttk.Button(steps, text="+ " + lab, width=10, command=lambda hz=hz: self.gen_step(hz)).grid(
                row=r, column=1, padx=2, pady=1)
        ttk.Label(f, text="Level (dBm)").grid(row=3, column=0, sticky="w", pady=8)
        lv = ttk.Frame(f)
        lv.grid(row=3, column=1, columnspan=5, sticky="w")
        sp = ttk.Spinbox(lv, textvariable=self.g_level, from_=-110, to=-10, increment=1, width=8,
                         font=("Helvetica", 16), command=lambda: self.gen_send("level"))
        sp.pack(side=tk.LEFT)
        sp.bind("<KeyRelease>", lambda ev: self.level_minus(sp))
        sp.bind("<Return>", lambda ev: self.level_set())
        sp.bind("<FocusOut>", lambda ev: self.level_set())
        # fixed levels, a click away
        for v in (-10, -20, -30, -40, -50, -60, -70, -80, -90, -100):
            ttk.Button(lv, text=f"{v} dBm", width=8, command=lambda v=v: self.level_set(v)).pack(
                side=tk.LEFT, padx=(8 if v == -10 else 1, 1))

        ttk.Label(f, text="Modulation").grid(row=4, column=0, sticky="w", pady=8)
        self.g_mod = tk.StringVar(value="off")
        m = ttk.Frame(f)
        m.grid(row=4, column=1, columnspan=5, sticky="w")
        for v in ("off", "am", "fm"):
            ttk.Radiobutton(m, text=v.upper() if v != "off" else "Off", value=v, variable=self.g_mod,
                            command=lambda: self.gen_send("mod")).pack(side=tk.LEFT, padx=4)
        self.g_modf, self.g_depth, self.g_dev = tk.StringVar(value="1000"), tk.StringVar(value="80"), \
            tk.StringVar(value="2500")
        for col, (lab, var) in enumerate((("Tone (Hz)", self.g_modf), ("AM depth (%)", self.g_depth),
                                          ("FM deviation (Hz)", self.g_dev))):
            ttk.Label(m, text=lab).pack(side=tk.LEFT, padx=(16, 2))
            w = ttk.Entry(m, textvariable=var, width=7)
            w.pack(side=tk.LEFT)
            w.bind("<Return>", lambda ev: self.gen_send("mod"))

        self.g_on = False
        # a label as the button: a Mac draws its own buttons and would not show the colours
        self.g_btn = tk.Label(f, text="RF OFF", width=14, height=2, font=("Helvetica", 16, "bold"),
                              bg=RF_OFF, fg="white", relief=tk.RAISED, bd=3, cursor="hand2")
        self.g_btn.bind("<Button-1>", lambda ev: self.gen_toggle())
        self.g_btn.grid(row=5, column=0, columnspan=2, sticky="w", pady=16)
        ttk.Label(f, text="Max. +6 dBm into the RF port of another tinySA. Escape switches the output off."
                  ).grid(row=6, column=0, columnspan=6, sticky="w")
        self.root.bind("<Escape>", lambda ev: self.gen_off())

    def level_minus(self, entry):
        """The level is always below 0 dBm: the minus comes by itself."""
        t = self.g_level.get()
        if t and (t[0].isdigit() or t[0] in ".,"):
            self.g_level.set("-" + t)
            entry.icursor(tk.END)

    def level_set(self, v=None):
        if v is None:
            try:
                v = -abs(num(self.g_level.get()))
            except ValueError:
                return
        self.g_level.set(f"{v:g}")
        self.gen_send("level")

    def gen_step(self, hz):
        try:
            f = num(self.g_freq.get()) * 1e6 + hz
        except ValueError:
            return
        self.g_freq.set(fmt_gen(max(f, 0)))
        self.gen_send("freq")

    def gen_send(self, what):
        if self.worker.mode != "generator":
            return
        try:
            f = int(num(self.g_freq.get()) * 1e6)
            lv = num(self.g_level.get())
            mf, dp, dv = int(num(self.g_modf.get())), int(num(self.g_depth.get())), int(num(self.g_dev.get()))
        except ValueError:
            self.status.set("Not a number")
            return
        cmds = []
        if what in ("freq", "all"):
            cmds.append(f"freq {f}")
        if what in ("level", "all"):
            cmds.append(f"level {lv:g}")
        if what in ("mod", "all"):
            mod = self.g_mod.get()
            cmds.append(f"modulation {mod}")
            if mod != "off":
                cmds.append(f"modulation freq {mf}")
                cmds.append(f"modulation depth {dp}" if mod == "am" else f"modulation deviation {dv}")
        if what == "all":
            cmds.append("output on" if self.g_on else "output off")
        self.worker.do(lambda d, cmds=cmds: [d.command(c) for c in cmds])

    def gen_send_all(self):
        self.g_on = False
        self.gen_show()
        self.gen_send("all")

    def gen_toggle(self):
        self.g_on = not self.g_on
        self.gen_show()
        on = self.g_on
        self.worker.do(lambda d: d.command("output on" if on else "output off"))

    def gen_off(self):
        if self.g_on:
            self.gen_toggle()

    def gen_show(self):
        # red while it sends, green when it is off
        self.g_btn.configure(text="RF ON" if self.g_on else "RF OFF", bg=RF_ON if self.g_on else RF_OFF,
                             relief=tk.SUNKEN if self.g_on else tk.RAISED)

    # =========================================================================
    # Screen
    # =========================================================================
    def build_screen(self):
        f = ttk.Frame(self.tabs, padding=8)
        self.tabs.add(f, text="  Screen  ")
        bar = ttk.Frame(f)
        bar.pack(side=tk.TOP, fill=tk.X)
        ttk.Label(bar, text="The tinySA works on its own here; this shows its screen live.").pack(side=tk.LEFT)
        ttk.Button(bar, text="Save PNG", command=self.screen_save).pack(side=tk.RIGHT)
        for z in (3, 2, 1):
            ttk.Button(bar, text=f"x{z}", width=4, command=lambda z=z: self.screen_zoom(z)).pack(side=tk.RIGHT, padx=1)
        ttk.Label(bar, text="Size:").pack(side=tk.RIGHT, padx=(0, 4))
        ttk.Button(bar, text="Read again", command=lambda: setattr(self.dev, "need_capture", True)
                   if self.dev else None).pack(side=tk.RIGHT, padx=4)
        self.s_view = tk.Label(f, bg="black", bd=0)
        self.s_view.pack(side=tk.TOP, pady=8)
        self.s_photo = None
        self.s_big = None
        self.s_zoom = 1
        self.s_ppm = None

    def screen_zoom(self, z):
        self.s_zoom = z
        self.s_big = None
        self.screen_show()
        # the window to the picture's size (not larger than the screen)
        w = min(max(1180, 480 * z + 40), self.root.winfo_screenwidth() - 40)
        h = min(max(800, 320 * z + 160), self.root.winfo_screenheight() - 80)
        self.root.geometry(f"{w}x{h}")

    def screen_show(self):
        if self.s_photo is None:
            return
        img = self.s_photo
        if self.s_zoom > 1:
            if self.s_big is None:
                self.s_big = tk.PhotoImage()
            self.s_big.blank()
            self.s_big.tk.call(self.s_big, "copy", self.s_photo, "-zoom", self.s_zoom, self.s_zoom)
            img = self.s_big
        self.s_view.configure(image=img)

    def screen_save(self):
        if not self.s_ppm:
            return
        path = filedialog.asksaveasfilename(defaultextension=".png", initialfile=time.strftime(
            "EasySA-screen-%Y%m%d-%H%M%S.png"), filetypes=[("PNG", "*.png")])
        if path:
            tk.PhotoImage(data=self.s_ppm, format="PPM").write(path, format="png")
            self.status.set(f"Saved: {path}")

    def tick(self):
        d = self.dev
        if d and self.worker.mode == "screen" and d.changed:
            self.s_ppm = d.ppm()
            if self.s_photo is None:
                self.s_photo = tk.PhotoImage(data=self.s_ppm, format="PPM")
            else:
                self.s_photo.configure(data=self.s_ppm, format="PPM")
            self.screen_show()
        self.root.after(40, self.tick)

    # =========================================================================
    def tab_changed(self, e):
        mode = ("spectrum", "generator", "screen")[self.tabs.index(self.tabs.select())]
        if mode != "spectrum" and self.worker.mode == "spectrum":
            self.was_running = self.worker.scanning
            self.set_run(False)
        if mode == "spectrum" and getattr(self, "was_running", False):
            self.root.after(300, lambda: self.set_run(True))      # sweeping again, as before
        if mode == self.worker.mode:
            return
        self.worker.do(lambda d, m=mode: self.worker.enter(m))
        if mode == "screen":
            self.status.set("Screen: use the tinySA itself. Back on another tab, the computer takes over again.")

    def quit(self):
        self.worker.scanning = False
        self.worker.running = False
        self.status.set("Handing the tinySA back ...")
        self.root.after(1500, self.root.destroy)


def main():
    ap = argparse.ArgumentParser(description="EasySA App: spectrum, generator and screen of a tinySA Ultra.")
    ap.add_argument("--port", help="serial port, e.g. /dev/cu.usbmodem4001 or COM5 (default: find it)")
    ap.add_argument("--list", action="store_true", help="list the serial ports and stop")
    args = ap.parse_args()
    if args.list:
        for p in serial.tools.list_ports.comports():
            ids = f"{p.vid:04x}:{p.pid:04x}" if p.vid is not None else "-"
            print(f"{p.device:30} {ids:10} {p.description}")
        return
    root = tk.Tk()
    app = App(root, args.port)
    signal.signal(signal.SIGINT, lambda *a: app.quit())
    try:
        root.mainloop()
    finally:
        app.worker.running = False
        app.worker.join(3)


if __name__ == "__main__":
    main()
