// EasySA WebFlasher: STM32 DfuSe over WebUSB (Chrome, Edge and other Chromium browsers).
//
// A tinySA in update mode is the built-in bootloader of its STM32 (USB 0483:df11):
// the STM32F303 of the tinySA Ultra, the STM32F072 of the small tinySA (2.8").
// This file speaks its protocol, the same one dfu-util uses: DFU 1.1 with ST's
// DfuSe commands (set address, erase page).
//
// The calibration lives at the end of the flash: from 0x0803C000 on the Ultra,
// from 0x0801D000 on the small tinySA. Only the pages the new firmware needs are
// erased, and nothing at or above that address is touched: there is no mass
// erase in this file.

'use strict';

const DFU = {
  DETACH: 0, DNLOAD: 1, UPLOAD: 2, GETSTATUS: 3, CLRSTATUS: 4, GETSTATE: 5, ABORT: 6,
  // states
  appIDLE: 0, appDETACH: 1, dfuIDLE: 2, dfuDNLOAD_SYNC: 3, dfuDNBUSY: 4, dfuDNLOAD_IDLE: 5,
  dfuMANIFEST_SYNC: 6, dfuMANIFEST: 7, dfuMANIFEST_WAIT_RESET: 8, dfuUPLOAD_IDLE: 9, dfuERROR: 10,
};

const FLASH_BASE = 0x08000000;
// The two models: flash of the chip, where calibration and settings begin
const MODELS = {
  ultra: {name: "tinySA Ultra", chip: "STM32F303", flash: 256 * 1024, config: 0x0803C000},
  basic: {name: "tinySA (2.8\")", chip: "STM32F072", flash: 128 * 1024, config: 0x0801D000},
};
const CONFIG_ADDR = MODELS.ultra.config;   // (the tests)
const FW_MAX = CONFIG_ADDR - FLASH_BASE;   // the largest firmware: 240 KB on the Ultra
const USB_FILTER = {vendorId: 0x0483, productId: 0xdf11};

const STATUS_TEXT = [
  'OK', 'errTARGET', 'errFILE', 'errWRITE', 'errERASE', 'errCHECK_ERASED', 'errPROG', 'errVERIFY',
  'errADDRESS', 'errNOTDONE', 'errFIRMWARE', 'errVENDOR', 'errUSBR', 'errPOR', 'errUNKNOWN', 'errSTALLEDPKT',
];

const sleep = ms => new Promise(r => setTimeout(r, ms));

// "@Internal Flash  /0x08000000/128*0002Kg" -> {name, start, sectors: [{start, size, count, flags}]}
function parseMemoryLayout(desc) {
  const m = /^@([^/]*)\/\s*0x([0-9a-fA-F]+)\s*\/(.*)$/.exec(desc || '');
  if (!m) return null;
  const layout = {name: m[1].trim(), start: parseInt(m[2], 16), sectors: [], size: 0};
  let addr = layout.start;
  for (const part of m[3].split(',')) {
    const s = /^\s*(\d+)\s*\*\s*(\d+)\s*([ BKM ])\s*([a-g])?/.exec(part);
    if (!s) continue;
    const mult = {' ': 1, B: 1, K: 1024, M: 1048576}[s[3]];
    const count = +s[1], size = +s[2] * mult;
    layout.sectors.push({start: addr, size, count, flags: s[4] || ''});
    addr += count * size;
  }
  layout.size = addr - layout.start;
  return layout;
}

// What a .bin is: a firmware for the tinySA Ultra (EasySA or the original) or for
// the small tinySA (EasySA Lite or the original), or not. model: "ultra" / "basic"
function checkFirmware(bytes) {
  const res = {ok: false, kind: '', version: '', model: '', problem: ''};
  if (bytes.length < 1024) { res.problem = 'The file is too small to be a firmware.'; return res; }
  const dv = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const sp = dv.getUint32(0, true), reset = dv.getUint32(4, true);
  if ((sp & 0xFFF00000) !== 0x20000000 || (reset & 0xFFF00001) !== 0x08000001) {
    res.problem = 'This is not a firmware for an STM32 (no vector table at the start).';
    return res;
  }
  const text = new TextDecoder('latin1').decode(bytes);
  const kinds = [
    [/EasySA-Lite_[0-9a-zA-Z_.-]{1,40}/, 'EasySA Lite', 'basic'],
    [/EasySA4_[0-9a-zA-Z_.-]{1,40}/, 'EasySA', 'ultra'],
    [/tinySA4_v?[0-9a-zA-Z_.-]{1,40}/, 'original tinySA Ultra firmware', 'ultra'],
    [/tinySA_[0-9a-zA-Z_.-]{1,40}/, 'original tinySA firmware', 'basic'],
  ];
  for (const [re, kind, model] of kinds) {
    const m = re.exec(text);
    if (!m) continue;
    res.kind = kind; res.version = m[0]; res.model = model;
    const max = MODELS[model].config - FLASH_BASE;
    if (bytes.length > max) {
      res.problem = `The file is ${bytes.length} bytes; the ${MODELS[model].name} has room for ${max} (${max / 1024} KB).`;
      return res;
    }
    res.ok = true;
    return res;
  }
  res.problem = 'This file is not a tinySA firmware (no EasySA or tinySA version in it).';
  return res;
}

class DfuSe {
  constructor(device, log) {
    this.dev = device;
    this.log = log || (() => {});
    this.intf = 0;
    this.alt = 0;
    this.xfer = 2048;
    this.layout = null;
  }

  // Standard GET_DESCRIPTOR
  async getDescriptor(type, index, length, langId = 0) {
    const r = await this.dev.controlTransferIn(
      {requestType: 'standard', recipient: 'device', request: 6, value: (type << 8) | index, index: langId}, length);
    if (r.status !== 'ok') throw new Error('USB: descriptor not read');
    return new Uint8Array(r.data.buffer, r.data.byteOffset, r.data.byteLength);
  }

  async getString(index) {
    if (!index) return '';
    const d = await this.getDescriptor(3, index, 255, 0x0409);
    let s = '';
    for (let i = 2; i + 1 < d[0] && i + 1 < d.length; i += 2) s += String.fromCharCode(d[i] | (d[i + 1] << 8));
    return s;
  }

  // The DFU interfaces (one alternate per memory) and the transfer size, from the configuration descriptor
  async readConfig() {
    const head = await this.getDescriptor(2, 0, 9);
    const total = head[2] | (head[3] << 8);
    const d = await this.getDescriptor(2, 0, total);
    const alts = [];
    let xfer = 0;
    for (let i = 0; i + 1 < d.length && d[i] > 0; i += d[i]) {
      const len = d[i], type = d[i + 1];
      if (type === 4 && d[i + 5] === 0xFE && d[i + 6] === 0x01)
        alts.push({intf: d[i + 2], alt: d[i + 3], iName: d[i + 8]});
      if (type === 0x21 && len >= 7) xfer = d[i + 5] | (d[i + 6] << 8);
    }
    for (const a of alts) {
      a.name = '';
      try { a.name = await this.getString(a.iName); } catch (e) { /* fall back below */ }
      if (!a.name) {
        const ai = this.dev.configuration?.interfaces.find(x => x.interfaceNumber === a.intf)
          ?.alternates.find(x => x.alternateSetting === a.alt);
        a.name = ai?.interfaceName || '';
      }
    }
    return {alts, xfer};
  }

  async open() {
    await this.dev.open();
    if (this.dev.configuration === null) await this.dev.selectConfiguration(1);
    const {alts, xfer} = await this.readConfig();
    if (!alts.length) throw new Error('This USB device has no DFU interface.');
    const flash = alts.find(a => /internal flash/i.test(a.name)) || alts[0];
    this.intf = flash.intf;
    this.alt = flash.alt;
    if (xfer) this.xfer = xfer;
    this.layout = parseMemoryLayout(flash.name);
    this.log(`Memory: ${flash.name || '(no name)'}, transfer size ${this.xfer} bytes`);
    if (!this.layout || this.layout.start !== FLASH_BASE)
      throw new Error('The memory layout of this device is not the one of a tinySA.');
    // the model from the size of the flash: 256 KB tinySA Ultra, 128 KB the small tinySA
    this.model = this.layout.size === MODELS.ultra.flash ? 'ultra' : this.layout.size === MODELS.basic.flash ? 'basic' : '';
    if (!this.model)
      throw new Error(`This chip has ${this.layout.size / 1024} KB flash: it is not a tinySA.`);
    this.config = MODELS[this.model].config;
    await this.dev.claimInterface(this.intf);
    await this.dev.selectAlternateInterface(this.intf, this.alt);
    await this.toIdle();
  }

  async close() {
    try { await this.dev.releaseInterface(this.intf); } catch (e) { /* gone */ }
    try { await this.dev.close(); } catch (e) { /* gone */ }
  }

  // DFU class requests
  async out(request, value, data) {
    const r = await this.dev.controlTransferOut(
      {requestType: 'class', recipient: 'interface', request, value, index: this.intf}, data || new ArrayBuffer(0));
    if (r.status !== 'ok') throw new Error(`USB: request ${request} failed (${r.status})`);
    return r;
  }

  async in(request, value, length) {
    const r = await this.dev.controlTransferIn(
      {requestType: 'class', recipient: 'interface', request, value, index: this.intf}, length);
    if (r.status !== 'ok') throw new Error(`USB: request ${request} failed (${r.status})`);
    return r.data;
  }

  async getStatus() {
    const d = await this.in(DFU.GETSTATUS, 0, 6);
    return {status: d.getUint8(0), poll: d.getUint8(1) | (d.getUint8(2) << 8) | (d.getUint8(3) << 16), state: d.getUint8(4)};
  }

  async toIdle() {
    let st = await this.getStatus();
    if (st.state === DFU.dfuERROR) { await this.out(DFU.CLRSTATUS, 0); st = await this.getStatus(); }
    if (st.state !== DFU.dfuIDLE) { await this.out(DFU.ABORT, 0); st = await this.getStatus(); }
    if (st.state !== DFU.dfuIDLE) throw new Error(`The bootloader is not ready (state ${st.state}).`);
  }

  // After a DNLOAD: wait until the bootloader has done it
  async waitDone(what) {
    for (let tries = 0; tries < 500; tries++) {
      const st = await this.getStatus();
      if (st.status !== 0) {
        try { await this.out(DFU.CLRSTATUS, 0); } catch (e) { /* keep the first error */ }
        throw new Error(`${what}: the bootloader reports ${STATUS_TEXT[st.status] || st.status}.`);
      }
      if (st.state === DFU.dfuDNLOAD_IDLE || st.state === DFU.dfuIDLE) return;
      if (st.state !== DFU.dfuDNBUSY && st.state !== DFU.dfuDNLOAD_SYNC)
        throw new Error(`${what}: unexpected state ${st.state}.`);
      await sleep(Math.max(st.poll, 1));
    }
    throw new Error(`${what}: no answer from the bootloader.`);
  }

  async command(bytes, what) {
    await this.out(DFU.DNLOAD, 0, new Uint8Array(bytes));
    await this.waitDone(what);
  }

  static addrBytes(cmd, addr) {
    return [cmd, addr & 0xff, (addr >>> 8) & 0xff, (addr >>> 16) & 0xff, (addr >>> 24) & 0xff];
  }

  async setAddress(addr) {
    await this.command(DfuSe.addrBytes(0x21, addr), `Set address 0x${addr.toString(16)}`);
  }

  async erasePage(addr) {
    if (addr < FLASH_BASE || addr >= this.config) throw new Error('Refused: erase outside the firmware area.');
    await this.command(DfuSe.addrBytes(0x41, addr), `Erase 0x${addr.toString(16)}`);
  }

  // The flash pages a firmware of len bytes covers, from the device's layout
  pagesFor(len) {
    const end = FLASH_BASE + len, pages = [];
    for (const s of this.layout.sectors)
      for (let i = 0; i < s.count; i++) {
        const a = s.start + i * s.size;
        if (a < end && a + s.size > FLASH_BASE) pages.push(a);
      }
    return pages;
  }

  // Erase, write and read back. progress(phase, done, total)
  async flash(bytes, progress) {
    const p = progress || (() => {});
    if (bytes.length > this.config - FLASH_BASE)
      throw new Error(`The firmware is larger than the ${(this.config - FLASH_BASE) / 1024} KB of this tinySA.`);
    const pages = this.pagesFor(bytes.length);
    if (pages.some(a => a >= this.config)) throw new Error('Refused: the firmware would reach the calibration.');

    this.log(`Erasing ${pages.length} pages (0x${FLASH_BASE.toString(16)} to 0x${(FLASH_BASE + bytes.length - 1).toString(16)}); the calibration stays.`);
    for (let i = 0; i < pages.length; i++) { await this.erasePage(pages[i]); p('erase', i + 1, pages.length); }

    this.log(`Writing ${bytes.length} bytes`);
    for (let off = 0; off < bytes.length; off += this.xfer) {
      const chunk = bytes.slice(off, Math.min(off + this.xfer, bytes.length));
      await this.setAddress(FLASH_BASE + off);
      await this.out(DFU.DNLOAD, 2, chunk);
      await this.waitDone(`Write 0x${(FLASH_BASE + off).toString(16)}`);
      p('write', Math.min(off + this.xfer, bytes.length), bytes.length);
    }

    this.log('Reading back to check');
    for (let off = 0; off < bytes.length; off += this.xfer) {
      const n = Math.min(this.xfer, bytes.length - off);
      await this.setAddress(FLASH_BASE + off);
      await this.out(DFU.ABORT, 0);
      const d = await this.in(DFU.UPLOAD, 2, n);
      await this.out(DFU.ABORT, 0);              // back to idle for the next address
      const got = new Uint8Array(d.buffer, d.byteOffset, d.byteLength);
      if (got.length < n) throw new Error(`Read back: ${got.length} of ${n} bytes.`);
      for (let i = 0; i < n; i++)
        if (got[i] !== bytes[off + i])
          throw new Error(`Check failed at 0x${(FLASH_BASE + off + i).toString(16)}. Flash again before you restart.`);
      p('verify', off + n, bytes.length);
    }
    this.log('Written and checked.');
  }

  // Start the new firmware
  async leave() {
    await this.setAddress(FLASH_BASE);
    await this.out(DFU.DNLOAD, 0, new ArrayBuffer(0));
    try { await this.getStatus(); } catch (e) { /* the tinySA restarts and leaves the USB */ }
    await this.close();
  }
}

if (typeof module !== 'undefined') module.exports = {DfuSe, DFU, MODELS, parseMemoryLayout, checkFirmware, FW_MAX, CONFIG_ADDR, FLASH_BASE, USB_FILTER};
