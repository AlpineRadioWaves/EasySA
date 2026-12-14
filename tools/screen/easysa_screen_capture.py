#!/usr/bin/env python3
"""
EasySA Screen Capture: shows the screen of a tinySA Ultra (EasySA or the original firmware)
live on a Mac (or a PC with Linux or Windows), over USB.

    pip3 install pyserial
    python3 easysa_screen_capture.py                 # finds the tinySA by itself
    python3 easysa_screen_capture.py --port /dev/cu.usbmodem4001 --scale 2

In the window:
    click            touches the tinySA screen there
    the jog beside   click its upper part (up), lower part (down) or PUSH; hold to repeat
    arrow keys, wheel  turn the jog too; Enter presses it (the jog: EasySA 0.23 and newer)
    S  or  Save      saves a screenshot (PNG) on the Desktop
    R                reads the whole screen again
    Space or Pause   stops / continues the live view
    1 / 2            size 1x / 2x
    Q                quit (always quit this way: it tells the tinySA to stop sending)

How: it reads the whole screen once ("capture"), then the tinySA sends every part of the
screen it draws, as it draws it ("refresh"): as fast as the tinySA's own display. EasySA
sends these parts packed ("rle"), the original firmware raw. With --poll it asks for the
whole screen again and again instead (slower, but the tinySA never waits for the Mac).
Only pyserial is needed: the picture is shown with Tk, which comes with Python from
python.org (Homebrew: brew install python-tk).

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
except ImportError:
    sys.exit("Tk is missing. Use Python from python.org, or with Homebrew:  brew install python-tk")

PROMPT = b"ch> "
JOG_W = 90                                         # the width of the jog beside the picture
STM32_VID, STM32_PID = 0x0483, 0x5740      # the tinySA's USB serial port

# RGB565 as read from the display (big endian) -> 3 bytes RGB, for every value
_LUT = [bytes((((v >> 11) & 31) * 255 // 31, ((v >> 5) & 63) * 255 // 63, (v & 31) * 255 // 31))
        for v in range(65536)]


def find_port():
    """The tinySA's serial port, or None."""
    ports = list(serial.tools.list_ports.comports())
    for p in ports:
        if p.vid == STM32_VID and p.pid == STM32_PID:
            return p.device
    for p in ports:                         # without USB ids (some systems)
        if "usbmodem" in p.device or "ttyACM" in p.device:
            return p.device
    return None


TAGS = (b"bulk\r\n", b"fill\r\n", b"rle8\r\n", b"scrl\r\n")
ECHOES = (b"touch", b"release", b"jog", b"refresh", b"usage", b"version", b"HW Version", b"EasySA", b"tinySA")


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
        while True:
            used = self.parse_capture(data, 0)
            if used is not None:
                break
            more = self.ser.read(max(1, self.ser.in_waiting))
            if not more:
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
        self.ser.timeout = 0.01                   # never wait long: touches and the jog go out at once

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
            # text (the echo of a touch, ...) or something lost: on to the next record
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

    def touch(self, x, y, down):
        self.ser.write(f"{'touch' if down else 'release'} {x} {y}\r".encode())

    def jog(self, what):
        """The jog: "up", "down" or "press" (EasySA 0.23 and newer)."""
        self.ser.write(f"jog {what}\r".encode())


class Viewer:
    def __init__(self, root, port, scale, poll):
        self.root, self.port_arg, self.scale, self.poll = root, port, scale, poll
        self.touches = queue.Queue()
        self.paused = False
        self.running = True
        self.recapture = False
        self.sa = None
        self.photo = None
        self.big = None
        self.last_ppm = None
        self.frames = 0
        self.status = tk.StringVar(value="Looking for the tinySA ...")

        root.title("EasySA Screen Capture")
        bar = tk.Frame(root)
        bar.pack(side=tk.TOP, fill=tk.X)
        tk.Button(bar, text="Save", command=self.save).pack(side=tk.LEFT, padx=4, pady=4)
        self.pause_btn = tk.Button(bar, text="Pause", command=self.toggle_pause)
        self.pause_btn.pack(side=tk.LEFT, padx=4, pady=4)
        tk.Button(bar, text="1x", command=lambda: self.set_scale(1)).pack(side=tk.LEFT, padx=2)
        tk.Button(bar, text="2x", command=lambda: self.set_scale(2)).pack(side=tk.LEFT, padx=2)
        tk.Label(bar, textvariable=self.status, anchor="w").pack(side=tk.LEFT, padx=8)
        body = tk.Frame(root, bg="#202020")
        body.pack(side=tk.TOP)
        self.view = tk.Label(body, bg="black", bd=0)
        self.view.pack(side=tk.LEFT)
        # the jog, to click: the upper part turns it up, the lower part down, the
        # middle presses it; held down, up and down repeat
        self.knob = tk.Canvas(body, width=JOG_W, height=320, bg="#202020", highlightthickness=0)
        self.knob.pack(side=tk.LEFT, fill=tk.Y)
        self.knob.bind("<ButtonPress-1>", self.knob_down)
        self.knob.bind("<ButtonRelease-1>", self.knob_up)
        self.knob.bind("<Configure>", lambda e: self.knob_draw())
        self.knob_part = None
        self.knob_repeat = None
        self.view.bind("<ButtonPress-1>", lambda e: self.on_mouse(e, True))
        self.view.bind("<ButtonRelease-1>", lambda e: self.on_mouse(e, False))
        for k, f in (("s", self.save), ("S", self.save), ("space", self.toggle_pause),
                     ("r", self.ask_capture), ("R", self.ask_capture), ("q", self.quit), ("Q", self.quit),
                     ("1", lambda: self.set_scale(1)), ("2", lambda: self.set_scale(2))):
            root.bind(f"<Key-{k}>" if len(k) == 1 else f"<{k}>", lambda e, f=f: f())
        # the jog: arrow keys, Enter, the mouse wheel / trackpad
        for k, j in (("Up", "up"), ("Right", "up"), ("Down", "down"), ("Left", "down"),
                     ("Return", "press"), ("KP_Enter", "press")):
            root.bind(f"<{k}>", lambda e, j=j: self.jog(j))
        self.view.bind("<MouseWheel>", self.on_wheel)                 # Mac, Windows
        self.view.bind("<Button-4>", lambda e: self.jog("up"))       # Linux
        self.view.bind("<Button-5>", lambda e: self.jog("down"))
        self.wheel = 0.0
        root.protocol("WM_DELETE_WINDOW", self.quit)

        threading.Thread(target=self.worker, daemon=True).start()
        root.after(40, self.show)

    # --- the serial side, in its own thread ---------------------------------
    def worker(self):
        t0 = time.time()
        while self.running:
            sa = self.sa
            try:
                if sa is None:
                    port = self.port_arg or find_port()
                    if not port:
                        self.set_status("No tinySA found: connect it over USB and switch it on")
                        time.sleep(1.5)
                        continue
                    sa = TinySA(port)
                    if not self.poll:
                        sa.start_stream()
                    self.sa = sa
                    self.set_status(f"{sa.version}  on  {port}")
                while not self.touches.empty():
                    t = self.touches.get()
                    if isinstance(t, str):
                        sa.jog(t)
                    else:
                        sa.touch(*t)
                    if self.poll:
                        sa.read_until(PROMPT)       # its echo and prompt
                if self.poll:
                    if self.paused:
                        time.sleep(0.05)
                        continue
                    sa.capture()
                else:
                    if self.recapture or sa.need_capture:
                        self.recapture = sa.need_capture = False
                        sa.request_capture()
                    sa.poll_stream()
                if time.time() - t0 >= 2:
                    rate = self.frames / (time.time() - t0)
                    self.set_status(f"{sa.version}  on  {sa.ser.port}   {rate:.0f} pictures/s"
                                    + ("   (poll)" if self.poll else ""))
                    self.frames, t0 = 0, time.time()
            except TimeoutError:
                if self.sa is None:                 # no answer while connecting: try again
                    self.set_status("The tinySA does not answer: trying again ...")
                    time.sleep(1.5)
                    continue
                # the tinySA is busy (e.g. changing screens): wait, the connection stays
                self.set_status(f"{sa.version}  on  {sa.ser.port}   waiting for the tinySA ...")
                try:
                    sa.ser.reset_input_buffer()
                except Exception:
                    pass
            except (OSError, serial.SerialException, ValueError) as e:
                if sa:
                    sa.close()
                self.sa = None
                self.set_status(f"Connection lost ({e}): trying again ...")
                time.sleep(1.5)
        if self.sa:
            self.sa.close()

    def set_status(self, text):
        try:
            self.root.after(0, self.status.set, text)
        except RuntimeError:
            pass

    # --- the window side ----------------------------------------------------
    def show(self):
        sa = self.sa
        if sa and sa.changed and not self.paused:
            self.last_ppm = sa.ppm()
            self.frames += 1
            self.draw()
        if self.running:
            self.root.after(40, self.show)          # at most 25 pictures a second

    def draw(self):
        if not self.last_ppm:
            return
        if self.photo is None:
            self.photo = tk.PhotoImage(data=self.last_ppm, format="PPM")
        else:
            self.photo.configure(data=self.last_ppm, format="PPM")
        img = self.photo
        if self.scale > 1:
            if self.big is None:
                self.big = tk.PhotoImage()
            self.big.blank()
            self.big.tk.call(self.big, "copy", self.photo, "-zoom", self.scale, self.scale)
            img = self.big
        self.view.configure(image=img)

    def set_scale(self, s):
        self.scale = s
        self.big = None
        self.draw()

    def jog(self, what):
        self.touches.put(what)

    # --- the jog to click ---------------------------------------------------
    def knob_geometry(self):
        h = max(self.knob.winfo_height(), 200)
        cx, cy, r = JOG_W // 2, h // 2, JOG_W // 2 - 8
        return cx, cy, r

    def knob_draw(self):
        c = self.knob
        c.delete("all")
        cx, cy, r = self.knob_geometry()
        lit = "#ff8c1a"                               # EasySA orange
        for part, y0, y1 in (("up", cy - 3 * r, cy - r // 2), ("down", cy + r // 2, cy + 3 * r)):
            fill = lit if self.knob_part == part else "#3a3a3a"
            c.create_rectangle(cx - r, y0, cx + r, y1, fill=fill, outline="#555555", width=1)
            ty = (y0 + y1) // 2
            s = r // 2
            pts = (cx - s, ty + s // 2, cx + s, ty + s // 2, cx, ty - s) if part == "up" else \
                  (cx - s, ty - s // 2, cx + s, ty - s // 2, cx, ty + s)
            c.create_polygon(pts, fill="black" if self.knob_part == part else "#e0e0e0")
        fill = lit if self.knob_part == "press" else "#4a4a4a"
        c.create_oval(cx - r, cy - r // 2 - r // 2, cx + r, cy + r // 2 + r // 2, fill=fill, outline="#777777", width=2)
        c.create_text(cx, cy, text="PUSH", fill="black" if self.knob_part == "press" else "#e0e0e0",
                      font=("Helvetica", 11, "bold"))
        c.create_text(cx, 14, text="JOG", fill="#909090", font=("Helvetica", 10))

    def knob_down(self, e):
        cx, cy, r = self.knob_geometry()
        if abs(e.y - cy) <= r:
            part = "press"
        elif e.y < cy and e.y >= cy - 3 * r:
            part = "up"
        elif e.y > cy and e.y <= cy + 3 * r:
            part = "down"
        else:
            return
        self.knob_part = part
        self.knob_draw()
        self.jog(part)
        if part != "press":                           # held: repeat
            self.knob_repeat = self.root.after(450, self.knob_again)

    def knob_again(self):
        if self.knob_part in ("up", "down"):
            self.jog(self.knob_part)
            self.knob_repeat = self.root.after(120, self.knob_again)

    def knob_up(self, e):
        if self.knob_repeat:
            self.root.after_cancel(self.knob_repeat)
            self.knob_repeat = None
        self.knob_part = None
        self.knob_draw()

    def on_wheel(self, e):
        # a trackpad sends many small steps: one jog step per notch
        self.wheel += e.delta / 2 if abs(e.delta) < 100 else e.delta / 120
        while abs(self.wheel) >= 1:
            self.jog("up" if self.wheel > 0 else "down")
            self.wheel -= 1 if self.wheel > 0 else -1

    def on_mouse(self, e, down):
        x, y = e.x // self.scale, e.y // self.scale
        self.touches.put((x, y, down))

    def ask_capture(self):
        self.recapture = True

    def toggle_pause(self):
        self.paused = not self.paused
        self.pause_btn.configure(text="Continue" if self.paused else "Pause")

    def save(self):
        if not self.last_ppm:
            return
        folder = os.path.expanduser("~/Desktop")
        if not os.path.isdir(folder):
            folder = os.path.expanduser("~")
        path = os.path.join(folder, time.strftime("EasySA-%Y%m%d-%H%M%S.png"))
        tk.PhotoImage(data=self.last_ppm, format="PPM").write(path, format="png")
        self.status.set(f"Saved: {path}")

    def quit(self):
        self.running = False
        self.root.after(400, self.root.destroy)     # the worker sends "refresh off" first


def main():
    ap = argparse.ArgumentParser(description="EasySA Screen Capture: the screen of a tinySA Ultra live on the computer, over USB.")
    ap.add_argument("--port", help="serial port, e.g. /dev/cu.usbmodem4001 (default: find it)")
    ap.add_argument("--scale", type=int, choices=(1, 2), default=1, help="window size 1x or 2x")
    ap.add_argument("--poll", action="store_true", help="ask for the whole screen again and again")
    ap.add_argument("--list", action="store_true", help="list the serial ports and stop")
    args = ap.parse_args()
    if args.list:
        for p in serial.tools.list_ports.comports():
            ids = f"{p.vid:04x}:{p.pid:04x}" if p.vid is not None else "-"
            print(f"{p.device:30} {ids:10} {p.description}")
        return
    root = tk.Tk()
    v = Viewer(root, args.port, args.scale, args.poll)
    signal.signal(signal.SIGINT, lambda *a: v.quit())     # Ctrl-C in the terminal: quit cleanly
    try:
        root.mainloop()
    finally:
        v.running = False
        time.sleep(0.3)
        if v.sa:
            v.sa.close()


if __name__ == "__main__":
    main()
