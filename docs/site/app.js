// EasySA Web App: screen mirror, spectrum and signal generator in the browser (Web Serial).
// Same commands as the EasySA App (tools/app/easysa_app.py). Works with EasySA and with
// the original tinySA Ultra firmware.
// EasySA by OE4JHW, GPL v3
"use strict";

// ============================================================================ helpers
const delay = ms => new Promise(r => setTimeout(r, ms));
const enc = new TextEncoder(), dec = new TextDecoder();
const PROMPT = enc.encode("ch> "), CRLF = enc.encode("\r\n");

class ByteQueue {
  constructor() { this.data = new Uint8Array(1 << 20); this.head = 0; this.tail = 0; }
  get length() { return this.tail - this.head; }
  push(chunk) {
    if (this.tail + chunk.length > this.data.length) {
      const n = this.length, need = n + chunk.length;
      const nd = need > this.data.length / 2 ? new Uint8Array(Math.max(need * 2, this.data.length)) : this.data;
      if (nd === this.data) this.data.copyWithin(0, this.head, this.tail);
      else nd.set(this.data.subarray(this.head, this.tail));
      this.data = nd; this.head = 0; this.tail = n;
    }
    this.data.set(chunk, this.tail);
    this.tail += chunk.length;
  }
  find(marker) {
    const d = this.data, m = marker, end = this.tail - m.length;
    outer: for (let i = this.head; i <= end; i++) {
      for (let k = 0; k < m.length; k++) if (d[i + k] !== m[k]) continue outer;
      return i - this.head;
    }
    return -1;
  }
  peek(i) { return this.data[this.head + i]; }
  take(n) { const out = this.data.slice(this.head, this.head + n); this.head += n; return out; }
  skip(n) { this.head += n; }
  clear() { this.head = this.tail = 0; }
}
class DeviceError extends Error {}
class BusyError extends Error {}      // the tinySA answered with a note in place of its screen

function fmtFreq(f) {
  if (f >= 1e9) return (f / 1e9).toFixed(6) + " GHz";
  if (f >= 1e6) return (f / 1e6).toFixed(4) + " MHz";
  if (f >= 1e3) return (f / 1e3).toFixed(3) + " kHz";
  return f.toFixed(0) + " Hz";
}
// a number with a point or a comma
function num(text) {
  const v = parseFloat(String(text).trim().replace(",", "."));
  if (!isFinite(v)) throw new Error("not a number: " + text);
  return v;
}
function rgb565ToImage(raw, w, h) {     // big endian RGB565
  const img = new ImageData(w, h), p = img.data;
  for (let i = 0, j = 0; i < w * h; i++, j += 4) {
    const v = (raw[2 * i] << 8) | raw[2 * i + 1];
    p[j] = ((v >> 11) & 31) * 255 / 31; p[j + 1] = ((v >> 5) & 63) * 255 / 63; p[j + 2] = (v & 31) * 255 / 31; p[j + 3] = 255;
  }
  return img;
}

// Bands for the spectrum (MHz); the IARU Region 1 limits, as EasySA's default
const SA_BANDS = [
  ["160 m", 1.81, 2.0], ["80 m", 3.5, 3.8], ["60 m", 5.3515, 5.3665], ["40 m", 7.0, 7.2], ["30 m", 10.1, 10.15],
  ["20 m", 14.0, 14.35], ["17 m", 18.068, 18.168], ["15 m", 21.0, 21.45], ["12 m", 24.89, 24.99], ["CB", 26.965, 27.405],
  ["10 m", 28.0, 29.7], ["8 m", 40.0, 41.0], ["6 m", 50.0, 52.0], ["4 m", 70.0, 70.5], ["FM radio", 87.5, 108], ["Airband", 118, 137],
  ["2 m", 144, 146], ["DAB+", 174, 240], ["70 cm", 430, 440], ["ISM 433", 433.05, 434.79], ["PMR446", 446.0, 446.2],
  ["ISM 868", 863, 870], ["ISM 915", 902, 928], ["900 MHz", 925, 960], ["23 cm", 1240, 1300], ["1800 MHz", 1805, 1880],
  ["WiFi 2.4", 2400, 2483.5], ["13 cm", 2300, 2450],
];

// ============================================================================ the two models
// The tinySA Ultra and the small tinySA (2.8", "Basic") differ in screen, commands and ranges
const SA_MODELS = {
  ultra: {name: "tinySA Ultra", width: 480, height: 320, zero: 174, maxMHz: 6000,
          rbw: ["auto", "1", "3", "10", "30", "100", "300", "850"],
          mods: [["off", "off"], ["am", "AM"], ["fm", "FM"]]},
  basic: {name: "small tinySA (2.8\")", width: 320, height: 240, zero: 128, maxMHz: 960,
          rbw: ["auto", "3", "10", "30", "100", "300", "600"],
          mods: [["off", "off"], ["am", "AM"], ["nfm", "FM narrow"], ["wfm", "FM wide"]],
          lowMax: 350e6, highMin: 240e6,                       // LOW and HIGH connectors
          level: {low: [-76, -6], high: [-38, 13]}},
};
// The model from the version: EasySA / tinySA4 is the Ultra, EasySA-Lite / tinySA the small one
function modelOf(version, lines) {
  if (/EasySA-Lite_/.test(version)) return "basic";
  if (/EasySA4_|tinySA4_/.test(version)) return "ultra";
  if (/^tinySA_/.test(version)) return "basic";
  if (lines.some(l => /HW Version/.test(l))) return "ultra";
  return null;                                   // unknown: the app asks
}
// The connector of the small tinySA for a range: "low", "high", or null if it spans both
function basicPort(lo, hi) {
  const b = SA_MODELS.basic;
  if (hi <= b.lowMax) return "low";
  if (lo >= b.highMin) return "high";
  return null;
}

// ============================================================================ the tinySA over Web Serial
// USB ids: the tinySA Ultra has its own (1781:0a44), the first tinySA the ST pair (0483:5740)
const USB_SERIAL = [{usbVendorId: 0x1781, usbProductId: 0x0a44}, {usbVendorId: 0x0483, usbProductId: 0x5740}];
class TinySA {
  constructor(port) {
    this.port = port; this.q = new ByteQueue(); this.waiter = null; this.closed = false;
    this.info = {easy: false, version: "", width: 480, height: 320, title: "tinySA", zero: 174, model: "ultra"};
    this.conn = "low";                           // the small tinySA: the connector in use
    this.lock = Promise.resolve();
  }
  run(fn) { const p = this.lock.then(fn, fn); this.lock = p.catch(() => {}); return p; }

  async open() {
    await this.port.open({baudRate: 115200, bufferSize: 1 << 16});
    this.writer = this.port.writable.getWriter();
    this.reader = this.port.readable.getReader();
    this.readLoop();
    await this.sync();
    await this.identify();
    return this.info;
  }
  async readLoop() {
    try {
      for (;;) {
        const {value, done} = await this.reader.read();
        if (done) break;
        if (value && value.length) { this.q.push(value); if (this.waiter) { const w = this.waiter; this.waiter = null; w(true); } }
      }
    } catch (e) { /* port lost */ }
    this.closed = true;
    if (this.waiter) { const w = this.waiter; this.waiter = null; w(false); }
    if (this.onlost) this.onlost();
  }
  async close() {
    this.closed = true;
    try { await this.reader.cancel(); } catch (e) {}
    try { this.reader.releaseLock(); } catch (e) {}
    try { this.writer.releaseLock(); } catch (e) {}
    try { await this.port.close(); } catch (e) {}
  }
  waitData(ms) {
    if (this.closed) return Promise.resolve(false);
    return new Promise(res => {
      const timer = setTimeout(() => { if (this.waiter === done) this.waiter = null; res(false); }, ms);
      const done = ok => { clearTimeout(timer); res(ok); };
      this.waiter = done;
    });
  }
  async write(s) { await this.writer.write(enc.encode(s)); }
  async need(n, idle, what) {
    while (this.q.length < n) if (!await this.waitData(idle)) throw new DeviceError(`${what} incomplete (${this.q.length} of ${n} bytes)`);
  }
  async readUntil(marker, idle) {
    for (;;) {
      const i = this.q.find(marker);
      if (i >= 0) return this.q.take(i + marker.length);
      if (!await this.waitData(idle)) throw new DeviceError("no answer from the tinySA");
    }
  }
  async drain(quiet = 300, limit = 10000) {
    const end = Date.now() + limit;
    this.q.clear();
    while (Date.now() < end && await this.waitData(quiet)) this.q.clear();
    this.q.clear();
  }
  async sync() {
    await this.write("refresh off\r");          // in case a program before left it streaming
    await this.drain();
    for (let i = 0; i < 3; i++) {
      await this.write("\r");
      try { await this.readUntil(PROMPT, 2000); await this.drain(50, 1000); return; } catch (e) { await this.drain(); }
    }
    throw new DeviceError("the tinySA does not answer");
  }
  async send(cmd) {
    await this.write(cmd + "\r");
    await this.readUntil(CRLF, 3000);           // the echo
  }
  // The prompt after a binary answer. The tinySA leaves it out when something happened at
  // the device while the command ran (a touch, the jog): then ask for a new one.
  async endPrompt(wait = 1000) {
    try { await this.readUntil(PROMPT, wait); }
    catch (e) {
      if (!(e instanceof DeviceError)) throw e;
      await this.write("\r");
      await this.readUntil(PROMPT, 3000);
      await this.drain(50, 500);
    }
  }
  async command(cmd, idle = 15000) {        // many commands wait for the end of a sweep
    await this.send(cmd);
    const out = await this.readUntil(PROMPT, idle);
    return dec.decode(out.subarray(0, out.length - PROMPT.length)).split(/\r?\n/).filter(l => l.trim());
  }
  async identify() {
    const i = this.info;
    const v = await this.command("version");
    i.version = (v[0] || "tinySA").trim();
    i.detected = modelOf(i.version, v);
    i.easy = /^EasySA/.test(i.version);
    i.title = i.version;
    this.setModel(i.detected || "ultra");
  }
  setModel(m) {
    const i = this.info, d = SA_MODELS[m];
    i.model = m; i.ultra = m === "ultra";
    i.width = d.width; i.height = d.height; i.zero = d.zero;
  }
  // the small tinySA: switch the connector (mode low|high input|output) when it changes
  async setPort(port, io) {
    if (this.info.model !== "basic" || (this.conn === port && this.io === io)) return;
    await this.command(`mode ${port} ${io}`);
    this.conn = port; this.io = io;
  }
  // the screen as RGBA ImageData ("capture": raw RGB565, or "BM" RLE8 in some firmware)
  async capture() {
    const {width: W, height: H} = this.info;
    await this.send("capture");
    // the tinySA sends its screen when the sweep it is doing has ended: in a slow scan
    // (narrow RBW, a wide band) that can take many seconds
    await this.need(2, 30000, "screen");
    // a note in place of the screen: "Command timeout" (a sweep longer than the 20 s the
    // tinySA's console waits), "keypad active", "usb disk mode active", ...
    const head = String.fromCharCode(this.q.peek(0), this.q.peek(1));
    if (["Co", "ke", "us", "fi"].includes(head)) {
      const i = this.q.find(CRLF);
      const line = i >= 0 && i < 60 ? dec.decode(this.q.take(i + 2)).trim() : "";
      if (/^(Command timeout|keypad active|usb disk mode active|firmware update active)/.test(line)) {
        await this.endPrompt(500);
        throw new BusyError(line);
      }
    }
    let img;
    if (this.q.peek(0) === 0x42 && this.q.peek(1) === 0x4d) {       // "BM"
      await this.need(10, 3000, "screen");
      const h = this.q.take(10), dv = new DataView(h.buffer);
      const w = dv.getUint16(2, true), hh = dv.getUint16(4, true), psize = dv.getUint16(8, true);
      if (w !== W || hh !== H || h[6] !== 8 || h[7] !== 1) throw new DeviceError("unknown screen format");
      await this.need(psize, 3000, "screen");
      const pal = this.q.take(psize);
      const raw = new Uint8Array(W * H * 2);
      for (let y = 0; y < H; y++) {
        await this.need(2, 3000, "screen");
        const s = this.q.take(2), size = s[0] | (s[1] << 8);
        await this.need(size, 3000, "screen");
        const row = this.q.take(size);
        let o = y * W * 2, p = 0, x = 0;
        while (x < W && p < row.length) {             // PackBits
          const c = row[p++];
          if (c < 128) { for (let k = 0; k <= c && x < W; k++, x++) { const i = row[p++] * 2; raw[o++] = pal[i]; raw[o++] = pal[i + 1]; } }
          else if (c > 128) { const i = row[p++] * 2; for (let k = 0; k < 257 - c && x < W; k++, x++) { raw[o++] = pal[i]; raw[o++] = pal[i + 1]; } }
        }
      }
      img = rgb565ToImage(raw, W, H);
    } else {
      await this.need(W * H * 2, 3000, "screen");
      img = rgb565ToImage(this.q.take(W * H * 2), W, H);
    }
    await this.endPrompt();
    return img;
  }
  // one sweep: levels in dBm. "scanraw": "{" then "x" + 16 bit (1/32 dB) per point, "}"
  async sweep(start, stop, points, partial) {
    await this.send(`scanraw ${Math.round(start)} ${Math.round(stop)} ${points}`);
    const lv = new Float32Array(points);
    let n = 0, last = performance.now();
    for (;;) {
      const i = this.q.find(enc.encode("{"));
      if (i >= 0) { this.q.skip(i + 1); break; }
      if (!await this.waitData(20000)) throw new DeviceError("the sweep did not start");
    }
    while (n < points) {
      if (this.q.length && this.q.peek(0) === 0x7d) {       // "}": the sweep ended early
        this.q.skip(1);
        await this.endPrompt(1000);
        throw new BusyError("sweep stopped at the tinySA");
      }
      while (this.q.length >= 3 && n < points) {
        if (this.q.peek(0) === 0x7d) break;
        if (this.q.peek(0) !== 0x78) throw new DeviceError("sweep data damaged");
        let v = this.q.peek(1) | (this.q.peek(2) << 8);
        if (v >= 32768) v -= 65536;
        lv[n++] = v / 32 - this.info.zero;
        this.q.skip(3);
      }
      if (partial && performance.now() - last > 150) { partial(lv, n); last = performance.now(); }
      const ended = this.q.length && this.q.peek(0) === 0x7d;
      if (n < points && !ended && !await this.waitData(20000)) throw new DeviceError("the sweep stopped");
    }
    await this.endPrompt(3000);
    return lv;
  }
  // the program takes the tinySA (EasySA shows "REMOTE"), or gives it back
  async enter(mode, old) {
    const basic = this.info.model === "basic";
    this.io = null;                              // the small tinySA: set its mode again
    const input = () => basic ? this.setPort(this.conn, "input") : this.command("mode input");
    if (old === "generator" && mode !== "generator") { await this.command("output off"); await input(); }
    if (mode === "mirror") {
      if (old && old !== "mirror") { await this.command("resume"); await this.command("ui on"); }
    } else {
      await this.command("pause"); await this.command("ui off");
      if (mode === "generator") {
        if (basic) await this.setPort(this.conn, "output"); else await this.command("mode output");
        await this.command("output off");
      } else await input();
    }
  }
  async leave() {
    const input = this.info.model === "basic" ? "mode low input" : "mode input";
    for (const c of ["output off", input, "rbw auto", "attenuate auto", "resume", "ui on"])
      try { await this.command(c); } catch (e) {}
  }
}

// ============================================================================ demo device
const DEMO_SCREENS = ["01-main-menu", "04-band-scan", "04c-waterfall", "02-signal-check", "07-transmitter-check",
                      "07c-harmonics", "09-signal-generator", "11-filter-test", "12-settings"];
class DemoSA {
  constructor() {
    this.info = {easy: true, version: "EasySA 0.29 (demo device)", width: 480, height: 320, title: "EasySA 0.29 (demo device)",
                 zero: 174, model: "ultra", ultra: true, detected: "ultra"};
    this.lock = Promise.resolve(); this.cache = {}; this.t0 = Date.now(); this.shown = -1;
    this.gen = {on: false, f: 0, level: 0};
  }
  run(fn) { const p = this.lock.then(fn, fn); this.lock = p.catch(() => {}); return p; }
  async open() { return this.info; }
  async close() {}
  async image(name) {
    if (this.cache[name]) return this.cache[name];
    const im = new Image(); im.src = "site/demo/" + name + ".png"; await im.decode();
    const c = document.createElement("canvas"); c.width = 480; c.height = 320;
    const g = c.getContext("2d"); g.drawImage(im, 0, 0);
    return (this.cache[name] = g.getImageData(0, 0, 480, 320));
  }
  async capture() {                 // a new screen every 4 s
    const k = Math.floor((Date.now() - this.t0) / 4000) % DEMO_SCREENS.length;
    if (k === this.shown) { await delay(100); return null; }
    this.shown = k;
    return this.image(DEMO_SCREENS[k]);
  }
  async sweep(start, stop, points, partial) {
    // FM broadcast, 2 m and 70 cm signals, a generator if it is on
    const sig = [[88.6e6, -42], [92.1e6, -55], [95.8e6, -38], [99.9e6, -61], [103.2e6, -47], [106.5e6, -52],
                 [145.5e6, -48], [144.8e6, Math.random() < .3 ? -60 : -200], [145.6e6, -65], [433.92e6, Math.random() < .2 ? -50 : -200],
                 [438.95e6, -70], [14.074e6, -80], [7.074e6, -78], [3.573e6, -85]];
    const lv = new Float32Array(points), rbw = Math.max((stop - start) / points * 1.5, 3e3);
    for (let i = 0; i < points; i++) {
      const f = start + (stop - start) * i / (points - 1);
      let p = Math.pow(10, (-108 + 3 * (Math.random() - .5)) / 10);
      for (const [fc, l] of sig) { const d = (f - fc) / Math.max(rbw, fc > 80e6 && fc < 110e6 ? 60e3 : 5e3); p += Math.pow(10, (l + Math.random()) / 10) * Math.exp(-d * d * 2.8); }
      lv[i] = 10 * Math.log10(p);
    }
    await delay(Math.min(800, 100 + points / 2));
    if (partial) partial(lv, points);
    return lv;
  }
  async command() { return []; }
  async enter() {}
  async leave() {}
  setModel() {}
  async setPort() {}
}

// ============================================================================ spectrum chart
const COL = {live: "#ffd400", max: "#ff5a36", avg: "#36c3ff", grid: "#2b2b2b", axis: "#9a9a9a", bg: "#101010", sel: "rgba(255,154,31,0.18)"};
function niceTicks(lo, hi, n = 6) {
  if (!(hi > lo)) hi = lo + 1;
  const raw = (hi - lo) / n, p = Math.pow(10, Math.floor(Math.log10(raw)));
  const step = [1, 2, 2.5, 5, 10].map(m => m * p).find(s => s >= raw) || 10 * p;
  const out = [];
  for (let v = Math.ceil(lo / step) * step; v <= hi + step * 1e-9; v += step) out.push(+v.toPrecision(12));
  return out;
}
class SpectrumChart {
  constructor(canvas, onMarker, onZoom) {
    this.c = canvas; this.onMarker = onMarker; this.onZoom = onZoom;
    this.start = 88e6; this.stop = 108e6; this.traces = []; this.marker = null; this.drag = null;
    canvas.addEventListener("pointerdown", e => this.down(e));
    new ResizeObserver(() => this.draw()).observe(canvas);
  }
  set(o) { Object.assign(this, o); this.draw(); }
  geom() { const r = this.c.getBoundingClientRect(); return {W: r.width, H: r.height, dpr: window.devicePixelRatio || 1, L: 56, R: 14, T: 30, B: 40}; }
  fAt(e) {
    const g = this.geom(), r = this.c.getBoundingClientRect();
    const x = Math.min(Math.max(e.clientX - r.left - g.L, 0), g.W - g.L - g.R);
    return this.start + x / (g.W - g.L - g.R) * (this.stop - this.start);
  }
  down(e) {
    const f0 = this.fAt(e), x0 = e.clientX;
    this.c.setPointerCapture(e.pointerId);
    const move = ev => { if (Math.abs(ev.clientX - x0) > 6) { this.drag = [f0, this.fAt(ev)]; this.draw(); } };
    const up = ev => {
      this.c.removeEventListener("pointermove", move); this.c.removeEventListener("pointerup", up);
      const d = this.drag; this.drag = null;
      if (d && Math.abs(d[1] - d[0]) > (this.stop - this.start) / 200) this.onZoom(Math.min(...d), Math.max(...d));
      else this.onMarker(this.fAt(ev));
      this.draw();
    };
    this.c.addEventListener("pointermove", move); this.c.addEventListener("pointerup", up);
  }
  yRange() {
    let hi = -Infinity;
    for (const t of this.traces) for (let i = 0; i < t.n; i++) if (t.y[i] > hi) hi = t.y[i];
    const top = isFinite(hi) ? Math.max(-60, Math.min(20, Math.ceil((hi + 8) / 10) * 10)) : -20;
    return [top - 100, top];
  }
  draw() {
    const g = this.geom(), c = this.c;
    if (!g.W || !g.H) return;
    c.width = Math.round(g.W * g.dpr); c.height = Math.round(g.H * g.dpr);
    const x = c.getContext("2d");
    x.setTransform(g.dpr, 0, 0, g.dpr, 0, 0);
    x.fillStyle = COL.bg; x.fillRect(0, 0, g.W, g.H);
    const pw = g.W - g.L - g.R, ph = g.H - g.T - g.B;
    const [y0, y1] = this.yRange();
    this.y = [y0, y1];
    const X = f => g.L + (f - this.start) / (this.stop - this.start) * pw, Y = v => g.T + (1 - (v - y0) / (y1 - y0)) * ph;
    x.font = "11px system-ui"; x.lineWidth = 1; x.fillStyle = COL.axis; x.strokeStyle = COL.grid;
    x.textAlign = "center"; x.textBaseline = "top";
    for (const v of niceTicks(this.start / 1e6, this.stop / 1e6, Math.max(3, pw / 90))) {
      const px = Math.round(X(v * 1e6)) + 0.5; x.beginPath(); x.moveTo(px, g.T); x.lineTo(px, g.T + ph); x.stroke();
      x.fillText(+v.toPrecision(9) + "", px, g.T + ph + 6);
    }
    x.textAlign = "right"; x.textBaseline = "middle";
    for (let v = y0; v <= y1; v += 10) {
      const py = Math.round(Y(v)) + 0.5; x.beginPath(); x.moveTo(g.L, py); x.lineTo(g.L + pw, py); x.stroke();
      x.fillText(v, g.L - 6, py);
    }
    x.strokeStyle = "#555"; x.strokeRect(g.L + 0.5, g.T + 0.5, pw, ph);
    x.textAlign = "center"; x.textBaseline = "bottom"; x.fillText("MHz", g.L + pw / 2, g.H - 2);
    x.save(); x.translate(12, g.T + ph / 2); x.rotate(-Math.PI / 2); x.textBaseline = "middle"; x.fillText("dBm", 0, 0); x.restore();
    x.save(); x.beginPath(); x.rect(g.L, g.T, pw, ph); x.clip();
    if (this.drag) { const a = X(this.drag[0]), b = X(this.drag[1]); x.fillStyle = COL.sel; x.fillRect(Math.min(a, b), g.T, Math.abs(b - a), ph); }
    if (!this.traces.length) {
      x.fillStyle = "#777"; x.font = "14px system-ui"; x.textAlign = "center"; x.fillText("no data – press Run or Single", g.L + pw / 2, g.T + ph / 2);
    }
    for (const t of this.traces) {
      x.strokeStyle = t.color; x.lineWidth = 1.5; x.beginPath();
      for (let i = 0; i < t.n; i++) { const px = g.L + i / (t.y.length - 1) * pw, py = Y(t.y[i]); i ? x.lineTo(px, py) : x.moveTo(px, py); }
      x.stroke();
    }
    if (this.marker) {
      const px = X(this.marker.f), py = Y(this.marker.v);
      x.strokeStyle = "#fff"; x.setLineDash([4, 4]); x.beginPath(); x.moveTo(px, g.T); x.lineTo(px, g.T + ph); x.stroke(); x.setLineDash([]);
      x.fillStyle = "#fff"; x.beginPath(); x.moveTo(px, py - 3); x.lineTo(px - 6, py - 13); x.lineTo(px + 6, py - 13); x.fill();
    }
    x.restore();
    let lx = g.L + pw - 6; x.textAlign = "right"; x.textBaseline = "middle"; x.font = "12px system-ui";
    for (const t of this.traces.slice().reverse()) {
      const w = x.measureText(t.name).width;
      x.fillStyle = "#ddd"; x.fillText(t.name, lx, g.T - 14);
      x.fillStyle = t.color; x.fillRect(lx - w - 18, g.T - 15, 12, 3); lx -= w + 30;
    }
  }
}

// ============================================================================ app
const app = {dev: null, mode: null, running: false, single: false, mirrorBusy: false, frames: [],
             live: null, max: null, avg: null, n: 0, cfg: null, marker: null, gen: {on: false}};
const st = (k, d) => { try { const v = localStorage.getItem("esa-" + k); return v === null ? d : v; } catch (e) { return d; } };
const sv = (k, v) => { try { localStorage.setItem("esa-" + k, v); } catch (e) {} };
let chart;

function appStatus(msg, cls) { const s = $("a-status"); s.removeAttribute("data-t"); s.textContent = msg; s.className = "a-status " + (cls || ""); }
function currentTab() { return (location.hash || "#home").slice(1); }
function subMode() { return st("sub", "mirror"); }

function appInit() {
  $("a-connect").onclick = () => app.dev ? disconnect() : connectSerial();
  $("a-demo").onclick = () => app.dev ? null : connectDev(new DemoSA());
  if (!("serial" in navigator)) { $("a-noserial").hidden = false; $("a-connect").disabled = true; }
  else navigator.serial.addEventListener("disconnect", () => { if (app.dev && !(app.dev instanceof DemoSA)) lost("USB disconnected"); });
  document.querySelectorAll(".subtab").forEach(b => b.onclick = () => subTab(b.dataset.s));
  window.addEventListener("beforeunload", () => { if (app.dev) app.dev.run(() => app.dev.leave()); });
  // mirror
  const z = $("a-zoom"); z.value = st("zoom", "1"); z.onchange = () => { sv("zoom", z.value); sizeScreen(); };
  $("a-live").onchange = () => scheduleFrame(50);
  $("a-save").onclick = saveScreen; $("a-copy").onclick = copyScreen;
  sizeScreen(); blankScreen("connect a tinySA");
  // spectrum
  $("a-model").onchange = async () => {
    const d = app.dev; if (!d) return;
    sv("model-" + d.info.version, $("a-model").value);
    d.setModel($("a-model").value);
    applyModel(); connectedStatus();
    const s = app.mode; app.mode = null;
    await enterMode(s || subMode());
  };
  const bs = $("s-band");
  for (const [v] of [["Custom"]].concat(SA_BANDS)) bs.add(new Option(v, v));
  bs.value = st("band", "FM radio");
  $("s-start").value = st("start", "87.5"); $("s-stop").value = st("stop", "108");
  for (const id of ["s-points", "s-rbw", "s-att"]) $(id).value = st(id, $(id).value);
  bs.onchange = () => {
    sv("band", bs.value);
    const b = SA_BANDS.find(x => x[0] === bs.value);
    if (b) { $("s-start").value = b[1]; $("s-stop").value = b[2]; specRange(); }
  };
  for (const id of ["s-start", "s-stop"]) $(id).onchange = () => { bs.value = "Custom"; sv("band", "Custom"); specRange(); };
  $("s-points").onchange = () => { sv("s-points", $("s-points").value); specRange(); };
  $("s-rbw").onchange = $("s-att").onchange = () => { sv("s-rbw", $("s-rbw").value); sv("s-att", $("s-att").value); sendReceiver(); };
  $("s-run").onclick = () => setRun(!app.running);
  $("s-single").onclick = () => { app.single = true; specLoop(); };
  $("s-out").onclick = () => { const a = num($("s-start").value), b = num($("s-stop").value), c = (a + b) / 2, h = (b - a);
    $("s-start").value = +Math.max(0.1, c - h).toFixed(6); $("s-stop").value = +(c + h).toFixed(6); bs.value = "Custom"; specRange(); };
  for (const k of ["live", "max", "avg"]) { $("s-" + k).checked = st("tr-" + k, k === "live" ? "1" : "0") === "1";
    $("s-" + k).onchange = () => { sv("tr-" + k, $("s-" + k).checked ? "1" : "0"); showTraces(); }; }
  $("s-clear").onclick = () => { app.max = app.avg = null; showTraces(); };
  $("s-peak").onclick = () => markerPeak(false); $("s-next").onclick = () => markerPeak(true);
  $("s-moff").onclick = () => { app.marker = null; showTraces(); };
  $("s-csv").onclick = saveCsv; $("s-png").onclick = saveChartPng;
  chart = new SpectrumChart($("s-canvas"), f => { app.marker = {f}; showTraces(); }, (a, b) => {
    $("s-start").value = +(a / 1e6).toFixed(6); $("s-stop").value = +(b / 1e6).toFixed(6); bs.value = "Custom"; specRange(); });
  specRange();
  // generator
  $("g-freq").value = st("g-freq", "145.500"); $("g-level").value = st("g-level", "-30");
  $("g-mod").value = st("g-mod", "off"); $("g-modf").value = st("g-modf", "1000");
  $("g-depth").value = st("g-depth", "80"); $("g-dev").value = st("g-dev", "3000");
  document.querySelectorAll("[data-step]").forEach(b => b.onclick = () => {
    try { $("g-freq").value = fmtGen(Math.max(0, num($("g-freq").value) * 1e6 + +b.dataset.step)); genSend("freq"); } catch (e) {}
  });
  document.querySelectorAll("[data-level]").forEach(b => b.onclick = () => { $("g-level").value = b.dataset.level; genSend("level"); });
  $("g-freq").onchange = () => { try { $("g-freq").value = fmtGen(num($("g-freq").value) * 1e6); } catch (e) {} genSend("freq"); };
  $("g-level").oninput = () => { const v = $("g-level").value; if (v && !/^[-−]/.test(v)) $("g-level").value = "-" + v; };
  $("g-level").onchange = () => genSend("level");
  for (const id of ["g-mod", "g-modf", "g-depth", "g-dev"]) $(id).onchange = () => genSend("mod");
  $("g-rf").onclick = () => { app.gen.on = !app.gen.on; genShow(); devCall(d => d.command(app.gen.on ? "output on" : "output off")); };
  document.addEventListener("keydown", e => { if (e.key === "Escape" && app.gen.on) $("g-rf").click(); });
  genShow(); applyModel();
  showSub(subMode());
  setConnected(false);
}

function showSub(s) {
  document.querySelectorAll(".subtab").forEach(b => b.classList.toggle("on", b.dataset.s === s));
  $("p-mirror").hidden = s !== "mirror"; $("p-spectrum").hidden = s !== "spectrum"; $("p-generator").hidden = s !== "generator";
  if (s === "spectrum") chart.draw();
}
async function subTab(s) {
  sv("sub", s); showSub(s);
  if (app.dev) connectedStatus();                 // no old message from another tab
  if (s !== "spectrum") setRun(false);
  if (app.dev) await enterMode(s);
  if (s === "mirror") scheduleFrame(50);
}
async function enterMode(s) {
  if (!app.dev || app.mode === s) return;
  const old = app.mode; app.mode = s;
  if (s !== "generator") { app.gen.on = false; genShow(); }
  await devCall(d => d.enter(s, old));
  if (s === "generator") { app.gen.on = false; genShow(); genSend("all"); }
  if (s === "spectrum") sendReceiver();
}

// ---------------------------------------------------------------- connection
async function connectSerial() {
  let port;
  try { port = await navigator.serial.requestPort({filters: USB_SERIAL});  }
  catch (e) { return; }
  connectDev(new TinySA(port));
}
async function connectDev(dev) {
  $("a-connect").disabled = $("a-demo").disabled = true;
  appStatus("Connecting …");
  try { await dev.open(); }
  catch (e) {
    try { await dev.close(); } catch (e2) {}
    appStatus("No connection: " + (e.message || e) + " – is the tinySA on, not in DFU mode, and no other program using it?", "err");
    $("a-connect").disabled = !("serial" in navigator); $("a-demo").disabled = false;
    return;
  }
  app.dev = dev; app.mode = null;
  dev.onlost = () => lost("connection lost");
  // the model: as chosen before for this firmware, as recognized, or asked
  let m = st("model-" + dev.info.version, "") || dev.info.detected;
  if (!m) m = await askModel(dev.info.version);
  dev.setModel(m);
  setConnected(true);
  applyModel();
  connectedStatus();
  await enterMode(subMode());
  scheduleFrame(200);
}
async function disconnect() {
  const d = app.dev; setRun(false);
  if (d) { try { await d.run(() => d.leave()); } catch (e) {} }
  app.dev = null; app.mode = null; app.gen.on = false; genShow();
  setConnected(false);
  if (d) await d.close();
  appStatus("Disconnected. The tinySA works on its own again.");
}
function connectedStatus() {
  const d = app.dev; if (!d) return;
  appStatus("Connected: " + d.info.title + " · " + SA_MODELS[d.info.model].name +
    (d.info.model === "basic" ? " – LOW up to 350 MHz, HIGH 240 to 960 MHz" : ""), "ok");
}
function askModel(version) {
  const dlg = $("a-ask");
  $("a-ask-v").textContent = version || "(no version)";
  return new Promise(res => {
    dlg.querySelectorAll("button").forEach(b => b.onclick = () => {
      dlg.close(); sv("model-" + version, b.dataset.m); res(b.dataset.m);
    });
    dlg.oncancel = e => e.preventDefault();      // an answer is needed
    dlg.showModal();
  });
}
// Controls that depend on the model: RBW, bands, modulation, the model's picker
function applyModel() {
  const m = app.dev ? app.dev.info.model : "ultra", d = SA_MODELS[m];
  $("a-model").hidden = !app.dev || app.dev instanceof DemoSA;
  $("a-model").value = m;
  const fill = (sel, opts, keep) => {
    const old = sel.value; sel.innerHTML = "";
    for (const [v, n] of opts) sel.add(new Option(n, v));
    sel.value = opts.some(o => o[0] === old) ? old : keep;
  };
  fill($("s-rbw"), d.rbw.map(v => [v, v]), "auto");
  const bands = [["Custom", "Custom"]].concat(SA_BANDS.filter(b => b[2] <= d.maxMHz).map(b => [b[0], b[0]]));
  fill($("s-band"), bands, "Custom");
  fill($("g-mod"), d.mods, "off");
  genSend("ui");
  sizeScreen();
}
function lost(why) {
  if (!app.dev) return;
  const d = app.dev; app.dev = null; app.mode = null; app.running = false; app.gen.on = false; genShow();
  setConnected(false); d.close();
  appStatus("Connection lost: " + why + ". Connect again.", "err");
}
function setConnected(on) {
  $("a-connect").textContent = on ? "Disconnect" : "Connect";
  $("a-connect").disabled = !on && !("serial" in navigator);
  $("a-demo").disabled = on;
  $("a-model").hidden = !on || app.dev instanceof DemoSA;
  $("a-device").textContent = on ? app.dev.info.title : "not connected";
  for (const id of ["s-run", "s-single", "g-rf"]) $(id).disabled = !on;
  if (!on) { setRun(false); blankScreen("connect a tinySA"); }
  else sizeScreen();
}
async function devCall(fn) {
  const d = app.dev;
  if (!d) return;
  try { return await d.run(() => fn(d)); }
  catch (e) {
    if (e instanceof BusyError) appStatus("The tinySA is busy (" + e.message + ").");
    else if (e instanceof DeviceError) {
      appStatus(String(e.message), "err");
      try { await d.run(() => d.sync && d.sync()); } catch (e2) { lost(e2.message); }
    } else lost(e.message || String(e));
  }
}

// ---------------------------------------------------------------- mirror
function sizeScreen() {
  const z = +$("a-zoom").value, i = app.dev ? app.dev.info : {width: 480, height: 320};
  const cv = $("a-screen");
  if (cv.width !== i.width || cv.height !== i.height) { cv.width = i.width; cv.height = i.height; blankScreen(""); }
  cv.style.width = i.width * z + "px"; cv.style.height = i.height * z + "px";
}
function blankScreen(text) {
  const cv = $("a-screen"), g = cv.getContext("2d");
  g.fillStyle = "#000"; g.fillRect(0, 0, cv.width, cv.height);
  if (text) { g.fillStyle = "#888"; g.font = "15px system-ui"; g.textAlign = "center"; g.fillText(text, cv.width / 2, cv.height / 2); }
}
function scheduleFrame(ms) { clearTimeout(app.ftimer); app.ftimer = setTimeout(mirrorTick, ms); }
async function mirrorTick() {
  if (!app.dev || !$("a-live").checked) return;
  if (currentTab() !== "app" || subMode() !== "mirror" || document.hidden) return scheduleFrame(500);
  if (app.mirrorBusy) return scheduleFrame(100);
  app.mirrorBusy = true;
  let next = 1000;
  try {
    const dev = app.dev;
    const img = await dev.run(() => dev.capture());
    if (img) {
      $("a-screen").getContext("2d").putImageData(img, 0, 0); next = 100;
      if (/^The tinySA is busy|^Screen:/.test($("a-status").textContent)) appStatus("Connected: " + dev.info.title, "ok");
      const now = performance.now(); app.frames = app.frames.filter(t0 => now - t0 < 3000).concat(now);
      if (app.frames.length > 1) $("a-fps").textContent = ((app.frames.length - 1) * 1000 / (app.frames.at(-1) - app.frames[0])).toFixed(1) + " pictures/s";
    } else next = 150;
  } catch (e) {
    if (e instanceof BusyError) {
      appStatus("The tinySA is busy (" + e.message + "): the screen comes when it is free.");
      next = 1000;
    } else if (e instanceof DeviceError && app.dev) {
      appStatus("Screen: " + e.message, "err");
      try { await app.dev.run(() => app.dev.sync()); } catch (e2) { lost(e2.message); }
    } else lost(e.message || String(e));
  }
  app.mirrorBusy = false;
  if (app.dev) scheduleFrame(next);
}
function scaledScreen() {
  const cv = $("a-screen"), z = +$("a-zoom").value, c = document.createElement("canvas");
  c.width = cv.width * z; c.height = cv.height * z;
  const g = c.getContext("2d"); g.imageSmoothingEnabled = false; g.drawImage(cv, 0, 0, c.width, c.height);
  return c;
}
const stamp = () => new Date().toISOString().replace(/[-:]/g, "").replace("T", "_").slice(0, 15);
function download(blob, name) { const a = document.createElement("a"); a.href = URL.createObjectURL(blob); a.download = name; a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 5000); }
function saveScreen() { scaledScreen().toBlob(b => download(b, `EasySA_${stamp()}.png`)); }
function copyScreen() {
  scaledScreen().toBlob(async b => {
    try { await navigator.clipboard.write([new ClipboardItem({"image/png": b})]); appStatus("Screen copied to the clipboard", "ok"); }
    catch (e) { appStatus("Copy not allowed by the browser: " + e.message, "err"); }
  });
}

// ---------------------------------------------------------------- spectrum
function specRange() {
  let a, b;
  try { a = num($("s-start").value) * 1e6; b = num($("s-stop").value) * 1e6; } catch (e) { appStatus(e.message, "err"); return; }
  if (b <= a) { appStatus("Stop must be above start", "err"); return; }
  sv("start", $("s-start").value); sv("stop", $("s-stop").value);
  app.cfg = [a, b, +$("s-points").value];
  app.live = app.max = app.avg = null; app.marker = null;
  chart.set({start: a, stop: b});
  showTraces();
}
function sendReceiver() {
  const rbw = $("s-rbw").value, att = $("s-att").value;
  devCall(async d => { await d.command("rbw " + rbw); await d.command("attenuate " + att); });
}
function setRun(on) {
  app.running = on && !!app.dev;
  $("s-run").textContent = app.running ? "Stop" : "Run"; $("s-run").classList.toggle("on", app.running);
  if (app.running) specLoop();
}
async function specLoop() {
  if (app.looping) return;
  app.looping = true;
  try {
    while (app.dev && (app.running || app.single) && subMode() === "spectrum") {
      if (app.mode !== "spectrum") await enterMode("spectrum");
      const cfg = app.cfg, t0 = performance.now();
      let port = "";
      if (app.dev.info.model === "basic") {      // the small tinySA: LOW or HIGH input for the range
        port = basicPort(cfg[0], cfg[1]);
        if (!port || cfg[1] > SA_MODELS.basic.maxMHz * 1e6) {
          appStatus("On the small tinySA a sweep stays within LOW (up to 350 MHz) or HIGH (240 to 960 MHz).", "err");
          setRun(false); app.single = false; break;
        }
        await devCall(d => d.setPort(port, "input"));
      }
      const lv = await devCall(d => d.sweep(cfg[0], cfg[1], cfg[2], (l, n) => { if (cfg === app.cfg) { app.live = l; app.n = n; showTraces(); } }));
      app.single = false;
      if (!lv || cfg !== app.cfg) continue;
      const dt = (performance.now() - t0) / 1000;
      app.live = lv; app.n = lv.length;
      if (!app.max) { app.max = Float32Array.from(lv); app.avg = Float32Array.from(lv); app.navg = 1; }
      else {
        app.navg = Math.min(app.navg + 1, 16);
        for (let i = 0; i < lv.length; i++) { if (lv[i] > app.max[i]) app.max[i] = lv[i]; app.avg[i] += (lv[i] - app.avg[i]) / app.navg; }
      }
      if (app.marker && app.marker.peak) markerPeak(false);
      showTraces();
      $("s-info").textContent = `Sweep ${dt.toFixed(2)} s · ${cfg[2]} points · ${fmtFreq((cfg[1] - cfg[0]) / (cfg[2] - 1))} per point` +
        (port ? ` · ${port.toUpperCase()} IN` : "");
      if (app.dev instanceof DemoSA) await delay(50);
    }
  } finally { app.looping = false; }
}
function shownTrace() {
  if ($("s-max").checked && app.max) return app.max;
  if ($("s-live").checked && app.live) return app.live;
  return app.avg || app.live;
}
function showTraces() {
  const tr = [];
  if ($("s-live").checked && app.live) tr.push({name: "Live", color: COL.live, y: app.live, n: app.n || app.live.length});
  if ($("s-max").checked && app.max) tr.push({name: "Max hold", color: COL.max, y: app.max, n: app.max.length});
  if ($("s-avg").checked && app.avg) tr.push({name: "Average", color: COL.avg, y: app.avg, n: app.avg.length});
  let m = null;
  const y = shownTrace();
  if (app.marker && y && app.cfg) {
    const [a, b, n] = app.cfg, i = Math.round((app.marker.f - a) / (b - a) * (n - 1));
    if (i >= 0 && i < y.length) { app.marker.i = i; m = {f: a + (b - a) * i / (n - 1), v: y[i]}; }
  }
  chart.set({traces: tr, marker: m});
  $("s-readout").innerHTML = m ? `<table><tr><td>Frequency</td><td>${fmtFreq(m.f)}</td></tr><tr><td>Level</td><td>${m.v.toFixed(1)} dBm</td></tr>` +
    `<tr><td>Power</td><td>${Math.pow(10, m.v / 10).toExponential(2)} mW</td></tr></table>` : "click the chart, or Peak";
}
function markerPeak(next) {
  const y = shownTrace(); if (!y || !app.cfg) return;
  const [a, b, n] = app.cfg;
  let best = -1;
  if (next && app.marker && app.marker.i !== undefined) {           // the next lower local maximum
    const cur = y[app.marker.i];
    for (let i = 1; i < y.length - 1; i++)
      if (y[i] >= y[i - 1] && y[i] >= y[i + 1] && y[i] < cur && Math.abs(i - app.marker.i) > 3 && (best < 0 || y[i] > y[best])) best = i;
  } else for (let i = 0; i < y.length; i++) if (best < 0 || y[i] > y[best]) best = i;
  if (best < 0) return;
  app.marker = {f: a + (b - a) * best / (n - 1), peak: !next};     // Peak follows the strongest signal
  showTraces();
}
function saveCsv() {
  if (!app.live || !app.cfg) return;
  const [a, b, n] = app.cfg, rows = ["frequency_hz,live_dbm,max_dbm,avg_dbm"];
  for (let i = 0; i < n; i++) rows.push([Math.round(a + (b - a) * i / (n - 1)), app.live[i].toFixed(2),
    app.max ? app.max[i].toFixed(2) : "", app.avg ? app.avg[i].toFixed(2) : ""].join(","));
  download(new Blob([rows.join("\n") + "\n"], {type: "text/csv"}), `EasySA_${stamp()}.csv`);
}
function saveChartPng() { $("s-canvas").toBlob(b => download(b, `EasySA_spectrum_${stamp()}.png`)); }

// ---------------------------------------------------------------- generator
function fmtGen(hz) { return (hz / 1e6).toFixed(6).replace(/0{1,3}$/, ""); }
function genShow() {
  const b = $("g-rf");
  b.textContent = app.gen.on ? "RF ON" : "RF OFF";
  b.classList.toggle("on", app.gen.on);
  $("g-state").textContent = app.gen.on ? "The tinySA sends. Esc switches it off." : "Output off";
}
function genSend(what) {
  sv("g-freq", $("g-freq").value); sv("g-level", $("g-level").value); sv("g-mod", $("g-mod").value);
  sv("g-modf", $("g-modf").value); sv("g-depth", $("g-depth").value); sv("g-dev", $("g-dev").value);
  const mod = $("g-mod").value, basic = app.dev && app.dev.info.model === "basic";
  // the small tinySA: fixed depth and deviations, only the tone can be set
  $("g-am").hidden = basic || mod !== "am"; $("g-fm").hidden = basic || mod !== "fm"; $("g-mf").hidden = mod === "off";
  let f = NaN;
  try { f = num($("g-freq").value) * 1e6; } catch (e) {}
  const port = basic ? (f <= SA_MODELS.basic.lowMax ? "low" : "high") : "";
  if (basic) {
    const [a, b] = SA_MODELS.basic.level[port];
    $("g-range").textContent = `${port.toUpperCase()} OUT: ${a} to ${b} dBm` + (f > SA_MODELS.basic.maxMHz * 1e6 ? " – the small tinySA ends at 960 MHz" : "");
  } else $("g-range").textContent = "";
  if (!app.dev || app.mode !== "generator") return;
  let lv, mf, dp, dv;
  try {
    lv = num($("g-level").value.replace("−", "-"));
    mf = Math.round(num($("g-modf").value)); dp = Math.round(num($("g-depth").value)); dv = Math.round(num($("g-dev").value));
    if (!isFinite(f)) throw new Error("frequency?");
  } catch (e) { appStatus(e.message, "err"); return; }
  if (basic && f > SA_MODELS.basic.maxMHz * 1e6) { appStatus("The small tinySA sends up to 960 MHz.", "err"); return; }
  const cmds = w => {
    const c = [];
    if (w === "freq" || w === "all") c.push("freq " + Math.round(f));
    if (w === "level" || w === "all") c.push("level " + lv);
    if (w === "mod" || w === "all") {
      c.push("modulation " + mod);
      if (mod !== "off") {
        c.push("modulation freq " + mf);
        if (!basic) c.push(mod === "am" ? "modulation depth " + dp : "modulation deviation " + dv);
      }
    }
    if (w === "all") c.push(app.gen.on ? "output on" : "output off");
    return c;
  };
  devCall(async d => {
    let w = what;
    if (basic && (d.conn !== port || d.io !== "output")) {     // another connector: set everything again
      await d.setPort(port, "output"); w = "all";
    }
    for (const c of cmds(w)) await d.command(c);
  });
}
