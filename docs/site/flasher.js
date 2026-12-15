// EasySA web flasher (WebUSB DfuSe, flasher/dfuse.js), for the tinySA Ultra (EasySA)
// and the small tinySA (EasySA Lite). Erases only the firmware area: calibration and
// settings are kept. "Current version" takes the firmware for the model it finds.
"use strict";
let manifest = null;

function versionLine() {
  return manifest ? t("version", manifest.version, manifest.lite ? manifest.lite.version : "–") : "";
}
function flasherApplyLang() { $("version").textContent = versionLine(); }
const modelName = m => t(m === "basic" ? "n_basic" : "n_ultra");

function log(msg) { const l = $("log"); l.textContent += msg + "\n"; l.scrollTop = l.scrollHeight; }
function status(msg, cls) { const s = $("status"); s.textContent = msg; s.className = cls || ""; }
function progress(frac) { $("bar").style.width = (Math.max(0, Math.min(1, frac)) * 100).toFixed(1) + "%"; }

async function loadManifest() {
  try {
    const r = await fetch("flasher/firmware/latest.json", {cache: "no-store"});
    manifest = await r.json();
  } catch (e) { log("latest.json: " + e); }
  applyLang();
}

async function sha256(bytes) {
  const h = new Uint8Array(await crypto.subtle.digest("SHA-256", bytes));
  return Array.from(h, b => b.toString(16).padStart(2, "0")).join("");
}

// The firmware: a file, or the current version for the model (fetched, its checksum checked)
async function readFirmware(model) {
  let name, data, expect = null;
  if (model === null) {
    const f = $("file").files[0];
    if (!f) throw new Error(t("e_nofile"));
    name = f.name; data = new Uint8Array(await f.arrayBuffer());
  } else {
    const m = model === "basic" ? manifest && manifest.lite : manifest;
    if (!m) throw new Error("latest.json");
    name = m.file; expect = m.sha256;
    status(t("st_load", name));
    const r = await fetch("flasher/firmware/" + name, {cache: "no-store"});
    if (!r.ok) throw new Error(name + ": HTTP " + r.status);
    data = new Uint8Array(await r.arrayBuffer());
  }
  const sha = await sha256(data);
  if (expect && sha !== expect) throw new Error(t("e_sha"));
  const c = checkFirmware(data);
  if (!c.ok) throw new Error(c.problem);
  log(`${name}: ${data.length} bytes, SHA-256 ${sha}`);
  log(t("st_check", c.kind, c.version));
  return {name, data, model: c.model};
}

async function flash() {
  $("flash").disabled = true;
  $("log").textContent = "";
  progress(0);
  let dev = null;
  try {
    const own = document.querySelector("input[name=fw]:checked").value === "file";
    let fw = own ? await readFirmware(null) : null;   // a file is checked before anything is touched
    status(t("st_select"));
    let usb;
    try { usb = await navigator.usb.requestDevice({filters: [USB_FILTER]}); }
    catch (e) { throw new Error(t("e_nodev")); }
    status(t("st_connect"));
    dev = new DfuSe(usb, log);
    try { await dev.open(); }
    catch (e) { if (/access|security|claim/i.test(e.message)) throw new Error(t("e_access")); throw e; }
    const found = t("st_detect", modelName(dev.model), dev.layout.size / 1024);
    status(found); log(found);
    if (!fw) fw = await readFirmware(dev.model);      // the current version for this model
    if (fw.model !== dev.model) throw new Error(t("e_wrong", modelName(fw.model), modelName(dev.model)));
    // erase 0..20 %, write 20..80 %, check 80..100 %
    const span = {erase: [0, .2, "st_erase"], write: [.2, .6, "st_write"], verify: [.8, .2, "st_verify"]};
    let shown = "";
    await dev.flash(fw.data, (ph, done, total) => {
      const [base, w, key] = span[ph];
      if (shown !== ph) { shown = ph; status(t(key)); }
      progress(base + w * done / total);
    });
    await dev.leave();
    dev = null;
    progress(1);
    status(t("st_done"), "ok");
    log(t("st_done"));
  } catch (e) {
    status(t("e_fail", e.message || e), "err");
    log(String(e));
  } finally {
    try { if (dev) await dev.close(); } catch (e) {}
    $("flash").disabled = !navigator.usb;
  }
}

function flasherInit() {
  $("flash").onclick = flash;
  $("file").onchange = () => { document.querySelector("input[value=file]").checked = true; };
  if (!navigator.usb) { $("nousb").hidden = false; $("flash").disabled = true; }
  loadManifest();
}
