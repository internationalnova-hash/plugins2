// ── Nova Console UI: British console strip ──────────────────────────────
// Talks to the plugin through JUCE WebSliderRelays ("__juce__slider<param>"):
// requestInitialUpdate on load, sliderDragStarted / valueChanged / sliderDragEnded
// for every change (so hosts record automation as one gesture).

const DESIGN_W = 1120;
const KIMG = { red: "red", green: "green", blue: "blue", black: "black", brown: "brown", grey: "grey", white: "cream", orange: "orange", purple: "purple" };
const SWEEP = 300, START = -150;

// Every parameter's default (matches PluginProcessor's layout)
const DEFAULTS = {
  console_mode: 1, quality: 1, oversampling: 1, input: 0, output: 0,
  preamp_on: 1, drive: 38, color: 50, trim: 0,
  filter_on: 1, hpf: 20, lpf: 20000, hpf_slope: 1, lpf_slope: 1,
  eq_on: 1,
  eq_low: 0, eq_low_freq: 90, eq_low_q: 0.62, eq_low_mode: 0,
  eq_low_mid: 0, eq_low_mid_freq: 420, eq_low_mid_q: 0.8,
  eq_high_mid: 0, eq_high_mid_freq: 2800, eq_high_mid_q: 0.85,
  eq_high: 0, eq_high_freq: 7600, eq_high_q: 0.7, eq_high_mode: 0,
  eq_air: 0, eq_air_freq: 14500, eq_air_q: 0.75, eq_air_mode: 0,
  comp_on: 1, comp_threshold: -16, comp_ratio: 4, comp_attack: 15, comp_release: 180, comp_mix: 100, comp_makeup: 0, comp_punch: 35,
  gate_on: 0, gate_threshold: -42, gate_attack: 8, gate_hold: 40, gate_release: 120, gate_range: -18, gate_smooth: 1,
  analog_on: 1, analog_heat: 28, analog_depth: 24, analog_width: 52, analog_drift: 12, analog_crosstalk: 0, analog_noise: 0,
  smart_gain: 0, focus_mode: 0, mix_assist: 50, sidechain_mode: 0,
};

// Factory presets: classic British-console starting points (only the changes from DEFAULTS).
const PRESETS = [
  { group: "START", name: "Default", p: {} },
  { group: "START", name: "Clean Console (just the sound of the desk)", p: { console_mode: 0, drive: 15, comp_on: 0, eq_on: 0, gate_on: 0, analog_heat: 15, analog_drift: 0 } },

  { group: "VOCALS", name: "Lead Vocal · British Polish", p: { hpf: 80, hpf_slope: 1, eq_low_mid: -2.5, eq_low_mid_freq: 300, eq_low_mid_q: 0.9, eq_high_mid: 2, eq_high_mid_freq: 3000, eq_high_mid_q: 0.8, eq_high: 3, eq_high_freq: 10000, eq_air: 2, comp_ratio: 4, comp_threshold: -18, comp_attack: 10, comp_release: 150, comp_makeup: 3, drive: 30, analog_heat: 25 } },
  { group: "VOCALS", name: "Rap Vocal · Upfront", p: { hpf: 100, eq_low_mid: -3, eq_low_mid_freq: 250, eq_low_mid_q: 1.1, eq_high_mid: 3, eq_high_mid_freq: 2500, eq_high_mid_q: 1.2, eq_high: 2.5, eq_high_freq: 9000, comp_ratio: 6, comp_threshold: -20, comp_attack: 5, comp_release: 100, comp_punch: 50, comp_makeup: 5, drive: 42, analog_heat: 30, focus_mode: 1 } },
  { group: "VOCALS", name: "Sung Vocal · Silky Air", p: { hpf: 90, eq_low_mid: -2, eq_low_mid_freq: 350, eq_high_mid: -1.5, eq_high_mid_freq: 3500, eq_high_mid_q: 1.4, eq_high: 2, eq_high_freq: 8000, eq_air: 3, eq_air_freq: 15000, comp_ratio: 3, comp_threshold: -20, comp_attack: 20, comp_release: 220, comp_makeup: 3, drive: 25, color: 60, analog_heat: 22 } },
  { group: "VOCALS", name: "Background Vocals · Tuck", p: { hpf: 150, eq_low_mid: -3, eq_low_mid_freq: 400, eq_high_mid: -1.5, eq_high_mid_freq: 3000, eq_high: 2, eq_air: 1.5, comp_ratio: 3, comp_threshold: -22, comp_attack: 15, comp_release: 200, analog_width: 75 } },
  { group: "VOCALS", name: "Podcast / Voice-Over", p: { hpf: 70, eq_low: 2, eq_low_freq: 110, eq_low_mid: -3, eq_low_mid_freq: 280, eq_high_mid: 2, eq_high_mid_freq: 3800, comp_ratio: 4, comp_threshold: -22, comp_attack: 8, comp_release: 160, comp_makeup: 5, gate_on: 1, gate_threshold: -48, gate_range: -14, smart_gain: 1 } },

  { group: "DRUMS", name: "Kick · Punch", p: { hpf: 30, eq_low: 4, eq_low_freq: 60, eq_low_mode: 1, eq_low_q: 0.9, eq_low_mid: -4, eq_low_mid_freq: 350, eq_low_mid_q: 1.2, eq_high_mid: 3, eq_high_mid_freq: 3500, eq_high_mid_q: 1.1, lpf: 12000, comp_ratio: 4, comp_threshold: -14, comp_attack: 25, comp_release: 80, comp_punch: 70, gate_on: 1, gate_threshold: -40, gate_range: -24, gate_hold: 30, gate_release: 80 } },
  { group: "DRUMS", name: "Snare · Crack", p: { hpf: 90, eq_low_mid: 2, eq_low_mid_freq: 220, eq_high_mid: 4, eq_high_mid_freq: 5000, eq_high_mid_q: 1.0, eq_high: 2, eq_high_freq: 9000, comp_ratio: 4, comp_threshold: -16, comp_attack: 10, comp_release: 120, comp_punch: 60, gate_on: 1, gate_threshold: -38, gate_range: -20, gate_hold: 50, gate_release: 120, drive: 45 } },
  { group: "DRUMS", name: "Toms · Big & Gated", p: { hpf: 60, eq_low: 3, eq_low_freq: 100, eq_low_mode: 1, eq_low_mid: -3, eq_low_mid_freq: 450, eq_high_mid: 2.5, eq_high_mid_freq: 4000, gate_on: 1, gate_threshold: -36, gate_range: -30, gate_hold: 120, gate_release: 250, comp_ratio: 3, comp_threshold: -16, comp_attack: 20 } },
  { group: "DRUMS", name: "Drum Bus · Glue", p: { hpf: 30, hpf_slope: 0, eq_low: 2, eq_low_freq: 60, eq_low_mid: -2, eq_low_mid_freq: 400, eq_high: 2, eq_high_freq: 10000, comp_ratio: 4, comp_threshold: -20, comp_attack: 30, comp_release: 100, comp_mix: 70, comp_punch: 40, analog_heat: 35 } },
  { group: "DRUMS", name: "Room Mics · Smash", p: { hpf: 60, eq_low_mid: -2, eq_low_mid_freq: 500, eq_high: 3, eq_high_freq: 8000, comp_ratio: 10, comp_threshold: -30, comp_attack: 0.5, comp_release: 60, comp_mix: 50, comp_makeup: 6, drive: 55, analog_heat: 45 } },

  { group: "INSTRUMENTS", name: "Bass DI · Weight", p: { hpf: 30, lpf: 8000, eq_low: 3, eq_low_freq: 80, eq_low_mid: -2, eq_low_mid_freq: 250, eq_high_mid: 2, eq_high_mid_freq: 1000, eq_high_mid_q: 1.0, comp_ratio: 4, comp_threshold: -18, comp_attack: 20, comp_release: 150, drive: 45, analog_heat: 35 } },
  { group: "INSTRUMENTS", name: "808 · Saturated", p: { hpf: 25, hpf_slope: 0, lpf: 12000, eq_low: 2, eq_low_freq: 50, eq_low_mode: 1, comp_ratio: 3, comp_threshold: -16, comp_attack: 25, comp_release: 120, drive: 55, color: 65, analog_heat: 45 } },
  { group: "INSTRUMENTS", name: "Acoustic Guitar · Sparkle", p: { hpf: 80, eq_low_mid: -3, eq_low_mid_freq: 220, eq_high_mid: 1.5, eq_high_mid_freq: 3000, eq_high: 2, eq_high_freq: 10000, eq_air: 2, comp_ratio: 3, comp_threshold: -18, comp_attack: 15, comp_release: 180 } },
  { group: "INSTRUMENTS", name: "Electric Guitar · Bite", p: { hpf: 90, lpf: 9000, eq_low_mid: -2, eq_low_mid_freq: 400, eq_high_mid: 3, eq_high_mid_freq: 2200, eq_high_mid_q: 1.1, comp_ratio: 2.5, comp_threshold: -16, drive: 40 } },
  { group: "INSTRUMENTS", name: "Piano & Keys · Clear", p: { hpf: 50, eq_low_mid: -2, eq_low_mid_freq: 300, eq_high_mid: 1, eq_high_mid_freq: 2500, eq_high: 2, eq_high_freq: 9000, comp_ratio: 2, comp_threshold: -16, comp_attack: 25, comp_release: 250 } },
  { group: "INSTRUMENTS", name: "Synth Pad · Wide", p: { hpf: 120, eq_low_mid: -2, eq_low_mid_freq: 350, eq_air: 2, comp_ratio: 2, comp_threshold: -18, analog_width: 80, analog_heat: 20 } },

  { group: "BUS & MASTER", name: "Mix Bus · Glue", p: { quality: 2, oversampling: 2, comp_ratio: 2, comp_threshold: -14, comp_attack: 30, comp_release: 300, comp_makeup: 2, eq_high: 1, eq_high_freq: 12000, eq_low: 1, eq_low_freq: 50, analog_heat: 20, analog_width: 55 } },
  { group: "BUS & MASTER", name: "Mix Bus · Loud & Wide", p: { quality: 2, oversampling: 2, comp_ratio: 4, comp_threshold: -18, comp_attack: 10, comp_release: 100, comp_punch: 60, comp_makeup: 3, analog_width: 70, analog_heat: 40, drive: 40 } },
  { group: "BUS & MASTER", name: "Master · Gentle Polish", p: { quality: 2, oversampling: 2, comp_ratio: 1.5, comp_threshold: -10, comp_attack: 30, comp_release: 200, eq_air: 1, drive: 20, analog_heat: 15, analog_drift: 6 } },
];

// ── bridge ──
const backend = window.__JUCE__ && window.__JUCE__.backend && typeof window.__JUCE__.backend.emitEvent === "function" ? window.__JUCE__.backend : null;
const emit = (id, ev) => { if (backend) backend.emitEvent("__juce__slider" + id, ev); };
const values = { ...DEFAULTS };
const views = {};   // param -> [render functions]
const view = (id, fn) => { (views[id] = views[id] || []).push(fn); };
const refresh = (id) => (views[id] || []).forEach((f) => f(values[id]));

function setParam (id, v, phase) {   // phase: "start" | "move" | "end" | undefined (one-shot gesture)
  values[id] = v; refresh(id);
  if (!phase || phase === "start") emit(id, { eventType: "sliderDragStarted" });
  emit(id, { eventType: "valueChanged", value: v });
  if (!phase || phase === "end") emit(id, { eventType: "sliderDragEnded" });
}
Object.keys(DEFAULTS).forEach((id) => {
  if (backend && typeof backend.addEventListener === "function")
    backend.addEventListener("__juce__slider" + id, (e) => {
      if (e && e.eventType === "valueChanged" && typeof e.value === "number" && !dragging.has(id)) { values[id] = e.value; refresh(id); }
    });
});
const dragging = new Set();

// ── knobs ──
function fmt (f, v) {
  if (f === "db") return (v > 0 ? "+" : "") + v.toFixed(1) + " dB";
  if (f === "pct") return Math.round(v) + "%";
  if (f === "hz") return v >= 1000 ? (v / 1000).toFixed(v >= 10000 ? 1 : 2) + " kHz" : Math.round(v) + " Hz";
  if (f === "ms") return (v < 10 ? v.toFixed(1) : Math.round(v)) + " ms";
  if (f === "q") return "Q " + v.toFixed(2);
  if (f === "ratio") return v.toFixed(1) + ":1";
  return String(v);
}
function buildKnob (k) {
  const id = k.dataset.p, lo = +k.dataset.min, hi = +k.dataset.max, log = !!k.dataset.log;
  const norm = (v) => log ? Math.log(v / lo) / Math.log(hi / lo) : (v - lo) / (hi - lo);
  const denorm = (n) => { n = Math.min(1, Math.max(0, n)); return log ? lo * Math.pow(hi / lo, n) : lo + (hi - lo) * n; };
  const marks = (k.dataset.marks || "").split(",").filter(Boolean);
  let s = '<svg class="scale" viewBox="-50 -50 100 100">';
  for (let i = 0; i <= 20; i++) { const a = (START + SWEEP * i / 20 - 90) * Math.PI / 180; s += `<circle cx="${(46 * Math.cos(a)).toFixed(2)}" cy="${(46 * Math.sin(a)).toFixed(2)}" r="${i % 5 ? 0.9 : 1.6}" fill="#e6e2d6"/>`; }
  marks.forEach((m, i) => { const t = marks.length > 1 ? i / (marks.length - 1) : 0; const a = (START + SWEEP * t - 90) * Math.PI / 180; s += `<text x="${(56 * Math.cos(a)).toFixed(1)}" y="${(56 * Math.sin(a) + 2.6).toFixed(1)}" font-size="6.5" font-weight="700" fill="#e9e9e4" text-anchor="middle" font-family="Helvetica Neue,Arial">${m}</text>`; });
  s += "</svg>";
  const kc = KIMG[k.dataset.c] || "grey";
  const d = document.createElement("div"); d.className = "dial";
  d.innerHTML = s + `<div class="rimimg" style="background-image:url(console/rim-${kc}.png)"></div><div class="rot"><div class="capimg" style="background-image:url(console/cap-${kc}.png)"></div></div>`;
  k.appendChild(d);
  const val = document.createElement("div"); val.className = "val"; k.appendChild(val);
  const rot = d.querySelector(".rot");
  view(id, (v) => { rot.style.setProperty("--a", (START + SWEEP * norm(v)) + "deg"); val.textContent = fmt(k.dataset.f, v); });
  let y0 = 0, n0 = 0, down = false;
  k.addEventListener("pointerdown", (e) => { e.preventDefault(); window.getSelection && window.getSelection().removeAllRanges(); down = true; y0 = e.clientY; n0 = norm(values[id]); k.setPointerCapture(e.pointerId); k.classList.add("turning"); dragging.add(id); setParam(id, values[id], "start"); });
  k.addEventListener("pointermove", (e) => { if (!down) return; setParam(id, denorm(n0 + (y0 - e.clientY) / (e.shiftKey ? 800 : 200)), "move"); });
  const end = () => { if (!down) return; down = false; k.classList.remove("turning"); dragging.delete(id); setParam(id, values[id], "end"); };
  k.addEventListener("pointerup", end); k.addEventListener("pointercancel", end);
  k.addEventListener("dblclick", () => setParam(id, DEFAULTS[id]));
  k.addEventListener("wheel", (e) => { e.preventDefault(); setParam(id, denorm(norm(values[id]) - Math.sign(e.deltaY) * (e.shiftKey ? 0.005 : 0.02))); }, { passive: false });
}
document.querySelectorAll(".k[data-p]").forEach(buildKnob);

document.addEventListener("selectstart", (e) => e.preventDefault());
document.addEventListener("dragstart", (e) => e.preventDefault());

// ── lamps, rockers, choice rows ──
document.querySelectorAll(".pb[data-p], .lampbtn[data-p]").forEach((b) => {
  const id = b.dataset.p;
  view(id, (v) => b.classList.toggle("on", v > 0.5));
  b.addEventListener("click", () => setParam(id, values[id] > 0.5 ? 0 : 1));
});
document.querySelectorAll(".seg[data-p], .modes[data-p]").forEach((row) => {
  const id = row.dataset.p, items = [...row.querySelectorAll("[data-v]")];
  view(id, (v) => items.forEach((it) => it.classList.toggle("on", +it.dataset.v === Math.round(v))));
  items.forEach((it) => it.addEventListener("click", () => setParam(id, +it.dataset.v)));
});

// ── presets ──
let presetIndex = 0;
const pName = document.getElementById("pName"), pList = document.getElementById("pList");
function applyPreset (i) {
  presetIndex = (i + PRESETS.length) % PRESETS.length;
  const target = { ...DEFAULTS, ...PRESETS[presetIndex].p };
  Object.keys(target).forEach((id) => { if (values[id] !== target[id]) setParam(id, target[id]); });
  document.getElementById("pLabel").textContent = PRESETS[presetIndex].name;
  renderList();
}
function renderList () {
  let h = "", g = "";
  PRESETS.forEach((p, i) => { if (p.group !== g) { g = p.group; h += `<div class="grp">${g}</div>`; } h += `<div data-i="${i}" class="${i === presetIndex ? "on" : ""}">${p.name}</div>`; });
  pList.innerHTML = h;
}
renderList();
document.getElementById("pPrev").addEventListener("click", () => applyPreset(presetIndex - 1));
document.getElementById("pNext").addEventListener("click", () => applyPreset(presetIndex + 1));
pName.addEventListener("click", (e) => { const it = e.target.closest("[data-i]"); if (it) { applyPreset(+it.dataset.i); pList.classList.remove("open"); return; } pList.classList.toggle("open"); });
document.addEventListener("click", (e) => { if (!pName.contains(e.target)) pList.classList.remove("open"); });

// ── A/B compare ──
const slots = { A: null, B: null }; let active = "A";
const abBtns = [...document.querySelectorAll("#ab [data-ab]")];
const showAB = () => abBtns.forEach((b) => b.classList.toggle("on", b.dataset.ab === active));
function loadSlot (snap) { Object.keys(snap).forEach((id) => { if (values[id] !== snap[id]) setParam(id, snap[id]); }); }
abBtns.forEach((b) => b.addEventListener("click", () => {
  const which = b.dataset.ab;
  if (which === "copy") { slots.B = { ...(active === "A" ? values : slots.A || values) }; if (active === "B") loadSlot(slots.B); b.classList.add("on"); setTimeout(() => b.classList.remove("on"), 350); return; }
  if (which === active) return;
  slots[active] = { ...values };
  active = which;
  if (slots[active]) loadSlot(slots[active]); else slots[active] = { ...values };
  showAB();
}));

// ── meters ──
function buildLed (el) { const n = +el.dataset.n, gr = !!el.dataset.gr; let h = ""; for (let i = 0; i < n; i++) { const c = gr ? "y" : (i >= n - 2 ? "r" : i >= n - 4 ? "y" : "g"); h += `<b class="${c}"></b>`; } el.innerHTML = h; }
document.querySelectorAll(".ledm").forEach(buildLed);
function setLed (el, frac, fromTop) { const bs = [...el.children], n = bs.length, lit = Math.round(Math.max(0, Math.min(1, frac)) * n); bs.forEach((b, i) => b.classList.toggle("on", fromTop ? i >= n - lit : i < lit)); }
const VU_P = [[-20, 0], [-10, 0.3], [-5, 0.5], [0, 0.7], [3, 0.95], [6, 1.05]];
function vuPos (vu) { if (vu <= -20) return 0; for (let i = 1; i < VU_P.length; i++) { const [a, pa] = VU_P[i - 1], [b, pb] = VU_P[i]; if (vu <= b) return pa + (pb - pa) * (vu - a) / (b - a); } return 1.05; }
function drawVU (p) {
  let s = "";
  for (let i = 0; i <= 10; i++) { const t = i / 10, an = (-50 + 100 * t) * Math.PI / 180; s += `<line x1="${90 + 70 * Math.sin(an)}" y1="${92 - 70 * Math.cos(an)}" x2="${90 + 78 * Math.sin(an)}" y2="${92 - 78 * Math.cos(an)}" stroke="${t > 0.7 ? "#a8261b" : "#2a241a"}" stroke-width="1.3"/>`; }
  s += `<path d="M ${90 + 70 * Math.sin(20 * Math.PI / 180)} ${92 - 70 * Math.cos(20 * Math.PI / 180)} A 70 70 0 0 1 ${90 + 70 * Math.sin(50 * Math.PI / 180)} ${92 - 70 * Math.cos(50 * Math.PI / 180)}" stroke="#a8261b" stroke-width="3" fill="none"/>`;
  ["-20", "-10", "-5", "0", "+3"].forEach((t, i) => { const q = [0, 0.3, 0.5, 0.7, 0.95][i], an = (-50 + 100 * q) * Math.PI / 180; s += `<text x="${90 + 86 * Math.sin(an)}" y="${92 - 86 * Math.cos(an) + 3}" font-size="8" font-weight="700" fill="${q > 0.69 ? "#a8261b" : "#2a241a"}" text-anchor="middle" font-family="Helvetica Neue,Arial">${t}</text>`; });
  s += `<text x="90" y="66" font-size="11" font-weight="800" fill="#2a241a" text-anchor="middle" letter-spacing="2" font-family="Helvetica Neue,Arial">VU</text>`;
  const an = (-50 + 100 * Math.min(1.05, p)) * Math.PI / 180;
  s += `<line x1="90" y1="96" x2="${90 + 82 * Math.sin(an)}" y2="${96 - 82 * Math.cos(an)}" stroke="#141210" stroke-width="1.4"/><circle cx="90" cy="96" r="6" fill="#1d1b18"/>`;
  document.getElementById("vu").innerHTML = s;
}
const toDb = (lin) => lin > 1e-6 ? 20 * Math.log10(lin) : -96;
const ledFrac = (db) => (db + 48) / 48;            // -48..0 dBFS
const GR_STEPS = [1, 2, 3, 5, 7, 10, 14, 20];
const inL = document.getElementById("inL"), inR = document.getElementById("inR"), oL = document.getElementById("oL"), oR = document.getElementById("oR"), grEl = document.getElementById("gr");
let vuNeedle = 0, lastMeter = 0;
window.updateMeters = function (inLevel, outLevel, grDb) {
  lastMeter = performance.now();
  const iDb = toDb(inLevel), oDb = toDb(outLevel);
  setLed(inL, ledFrac(iDb)); setLed(inR, ledFrac(iDb));
  setLed(oL, ledFrac(oDb)); setLed(oR, ledFrac(oDb));
  const gr = Math.abs(grDb || 0); setLed(grEl, GR_STEPS.filter((t) => gr >= t).length / GR_STEPS.length, true);
  // VU: 0 VU = -18 dBFS, ballistics ~300 ms
  const target = vuPos(oDb + 18);
  vuNeedle += (target - vuNeedle) * (target > vuNeedle ? 0.22 : 0.12);
  drawVU(vuNeedle);
};
drawVU(0);

// ── fit the strip to the editor window ──
function fit () {
  const stage = document.getElementById("stage"), plugin = document.getElementById("plugin");
  const s = Math.min(window.innerWidth / DESIGN_W, window.innerHeight / plugin.offsetHeight);
  stage.style.transform = `scale(${s})`;
  stage.style.left = ((window.innerWidth - DESIGN_W * s) / 2) + "px";
  stage.style.top = ((window.innerHeight - plugin.offsetHeight * s) / 2) + "px";
}
document.getElementById("plugin").style.width = DESIGN_W + "px";
fit(); addEventListener("resize", fit); setInterval(fit, 400);

// ── initial state from the plugin (saved session values) ──
Object.keys(DEFAULTS).forEach((id) => refresh(id));
Object.keys(DEFAULTS).forEach((id) => emit(id, { eventType: "requestInitialUpdate" }));
// browser preview without the plugin: animate the meters
if (!backend) { let t = 0; setInterval(() => { t += 0.06; const l = 0.35 + 0.2 * Math.sin(t * 1.7) + 0.1 * Math.sin(t * 5.3); window.updateMeters(l, l * 0.95, Math.max(0, (l - 0.3) * 30)); }, 33); }
