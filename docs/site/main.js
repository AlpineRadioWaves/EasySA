// EasySA site: tabs and languages
"use strict";
const $ = id => document.getElementById(id);

function applyLang() {
  document.documentElement.lang = lang;
  document.querySelectorAll("[data-t]").forEach(e => { e.textContent = t(e.dataset.t); });
  LANGS.forEach(l => $("l-" + l).classList.toggle("on", lang === l));
  flasherApplyLang();
  if (manifest) $("ov-version").textContent = t("version", manifest.version);
}

LANGS.forEach(l => {
  const b = document.createElement("button");
  b.id = "l-" + l;
  b.textContent = l.toUpperCase();
  b.onclick = () => {
    lang = l;
    try { localStorage.setItem("easysa-lang", l); } catch (e) {}
    applyLang();
  };
  $("langs").appendChild(b);
});

function showTab() {
  let tab = (location.hash || "#home").slice(1);
  if (!["home", "flasher", "app"].includes(tab)) tab = "home";
  for (const s of ["home", "flasher", "app"]) $("t-" + s).hidden = s !== tab;
  document.querySelectorAll(".tabs a").forEach(a => a.classList.toggle("on", a.dataset.tab === tab));
  if (tab === "app") { scheduleFrame(50); chart.draw(); }
}
window.addEventListener("hashchange", showTab);
document.addEventListener("visibilitychange", () => { if (!document.hidden) scheduleFrame(50); });

applyLang();
flasherInit();
appInit();
showTab();
