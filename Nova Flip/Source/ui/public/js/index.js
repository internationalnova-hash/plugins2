// Nova Flip page. Talks to the plugin through JUCE native functions; in a normal browser
// it runs on demo data so the layout can be checked.
import { getNativeFunction } from "./juce/index.js";

// JUCE's bridge script puts a placeholder __JUCE__ in a plain browser: only the real plugin lists its functions
const inPlugin = !!(window.__JUCE__ && window.__JUCE__.initialisationData && (window.__JUCE__.initialisationData.__juce__functions || []).length);
const cache = {};
function native(name, ...args) {
  if (!inPlugin) return Promise.resolve(Demo.call(name, ...args));
  cache[name] = cache[name] || getNativeFunction(name);
  return cache[name](...args);
}
const act = (...a) => native("act", ...a);
const $ = id => document.getElementById(id);
window.addEventListener("error", e => { try { native("jsError", String(e.message)); } catch (_) {} });

const READAS = ["Everything (chords + melody)", "Top melody", "Bass notes", "Chords only"];
const PARTS = ["Counter-melody", "Bassline", "808", "Chords under it", "Harmony (3rds)", "Arp"];
const PART_IDS = ["pCounter", "pBass", "p808", "pChords", "pHarmony", "pArp"];
const PART_COL = ["#b98cff", "#ff6b6b", "#ff8f5a", "#6fb3ff", "#ff6fb5", "#ffd25a"];
const GENRES = ["Trap", "Drill", "R&B", "Latin Urban", "Reggaeton", "Afrobeats", "Pop", "House", "Lo-fi", "Gospel"];
const TEAL = "#3fd1b5", GOLD = "#ffb547";

let state = null, params = {}, frame = { beat: -1 };

// ── scaling ────────────────────────────────────────────────────────────────
const DW = 1180, DH = 690;
let S = 1;
function applyScale() { S = Math.max(0.3, Math.min(window.innerWidth / DW, window.innerHeight / DH)); $("app").style.transform = `scale(${S})`; drawAll(); }
window.addEventListener("resize", applyScale);
setInterval(() => { const s = Math.max(0.3, Math.min(window.innerWidth / DW, window.innerHeight / DH)); if (Math.abs(s - S) > 0.001) applyScale(); }, 300);

// ── controls ───────────────────────────────────────────────────────────────
function setParam(id, v, final = true) { params[id] = v; native("setParam", id, v, final); }
function chips(el, labels, onClick, cls = "") {
  el.innerHTML = labels.map((l, i) => `<span class="chip ${cls}" data-i="${i}">${l}</span>`).join("");
  el.querySelectorAll(".chip").forEach(c => c.onclick = () => onClick(+c.dataset.i));
}
chips($("readAs"), READAS, i => setParam("readAs", i), "t");
chips($("parts"), PARTS, i => setParam(PART_IDS[i], params[PART_IDS[i]] > 0.5 ? 0 : 1));
chips($("genres"), GENRES, i => setParam("genre", i));
document.querySelectorAll(".tog").forEach(t => t.onclick = () => setParam(t.dataset.p, params[t.dataset.p] > 0.5 ? 0 : 1));
document.querySelectorAll(".slider").forEach(sl => {
  const bar = sl.querySelector(".bar"), id = sl.dataset.p, lo = +sl.dataset.min, hi = +sl.dataset.max;
  const at = e => { const r = bar.getBoundingClientRect(); return lo + Math.max(0, Math.min(1, (e.clientX - r.left) / r.width)) * (hi - lo); };
  let down = false;
  bar.onpointerdown = e => { down = true; bar.setPointerCapture(e.pointerId); setParam(id, at(e), false); renderControls(); };
  bar.onpointermove = e => { if (down) { setParam(id, at(e), false); renderControls(); } };
  bar.onpointerup = e => { if (!down) return; down = false; setParam(id, at(e), true); renderControls(); };
});
document.querySelectorAll(".tab").forEach(t => t.onclick = () => act("tab", +t.dataset.tab));
$("bErase").onclick = () => act("erase");
$("bReplace").onclick = () => act("choose");
$("bChoose").onclick = e => { e.stopPropagation(); act("choose"); };
$("empty").onclick = () => act("choose");

function fmt(f, v) {
  if (f === "ms") return Math.round(v) + " ms";
  if (f === "mix") return v < 45 ? "sample" : v > 55 ? "MIDI" : "even";
  return Math.round(v) + "%";
}
function renderControls() {
  document.querySelectorAll(".slider").forEach(sl => {
    const v = params[sl.dataset.p] ?? 0, lo = +sl.dataset.min, hi = +sl.dataset.max, t = (v - lo) / (hi - lo) * 100;
    sl.querySelector("i").style.width = t + "%"; sl.querySelector("b").style.left = t + "%";
    sl.querySelector("span:last-child").textContent = fmt(sl.dataset.fmt, v);
  });
  document.querySelectorAll(".tog").forEach(t => t.querySelector("i").classList.toggle("on", (params[t.dataset.p] ?? 0) > 0.5));
  $("readAs").querySelectorAll(".chip").forEach((c, i) => c.classList.toggle("on", Math.round(params.readAs ?? 0) === i));
  $("genres").querySelectorAll(".chip").forEach((c, i) => c.classList.toggle("on", Math.round(params.genre ?? 3) === i));
  $("parts").querySelectorAll(".chip").forEach((c, i) => c.classList.toggle("on", (params[PART_IDS[i]] ?? 0) > 0.5));
}

// ── drop a sample anywhere ─────────────────────────────────────────────────
const dropTargets = () => [$("sample"), $("empty")];
window.addEventListener("dragover", e => { e.preventDefault(); dropTargets().forEach(t => t.classList.add("drop")); });
window.addEventListener("dragleave", e => { if (e.target === document.documentElement || e.clientX <= 0) dropTargets().forEach(t => t.classList.remove("drop")); });
window.addEventListener("drop", e => {
  e.preventDefault(); dropTargets().forEach(t => t.classList.remove("drop"));
  const f = e.dataTransfer && e.dataTransfer.files && e.dataTransfer.files[0];
  if (!f) return;
  const rd = new FileReader();
  rd.onload = () => {
    const bytes = new Uint8Array(rd.result), CH = 384 * 1024, total = Math.max(1, Math.ceil(bytes.length / CH));
    for (let i = 0; i < total; i++) {
      let s = ""; const part = bytes.subarray(i * CH, (i + 1) * CH);
      for (let j = 0; j < part.length; j += 0x8000) s += String.fromCharCode.apply(null, part.subarray(j, j + 0x8000));
      native("dropChunk", f.name, btoa(s), i, total);
    }
  };
  rd.readAsArrayBuffer(f);
});

// ── state → page ───────────────────────────────────────────────────────────
function noteCount(v) { return v ? v.length : 0; }
function renderState() {
  const s = state || {};
  const tab = s.tab || 0;
  document.querySelectorAll(".tab").forEach(t => t.classList.toggle("on", +t.dataset.tab === tab));
  $("sideRead").style.display = tab === 0 ? "" : "none";
  $("sideWrite").style.display = tab === 1 ? "" : "none";
  $("empty").style.display = s.hasSample ? "none" : "flex";
  $("busy").classList.toggle("on", !!s.analysing);
  $("status").textContent = s.analysing ? "" : (s.status || "");
  const bars = s.length ? Math.round(s.length / 4 * 10) / 10 : 0;
  $("pTempo").innerHTML = s.bpm ? `Tempo <b>${Math.round(s.bpm * 10) / 10} BPM</b> · from ${s.bpmFrom}` : "Tempo <b>—</b>";
  $("pKey").innerHTML = s.key ? `Key <b>${s.key}</b> · ${s.keySure ? "heard in the sample" : "best guess"}` : "Key <b>—</b>";
  $("pLen").innerHTML = s.length ? `Length <b>${bars} bar${bars === 1 ? "" : "s"}</b>` : "Length <b>—</b>";
  $("sInfo").textContent = s.hasSample ? `${s.file || "sample"} · ${(s.seconds || 0).toFixed(1)} s${s.notes ? " · " + s.notes.length + " notes" : ""}` : "";

  // cards
  const cards = $("cards");
  let h = "";
  if (tab === 0) {
    h += `<div class="card"><div class="pt"><span><i style="background:${TEAL}"></i>Sample notes</span><span style="color:var(--dim);font-weight:500">${noteCount(s.notes)}</span></div><div class="sub">Drag them out from the bar at the bottom</div></div>`;
    h += `<div class="card"><div class="pt"><span>Chords heard</span></div><div class="sub">${(s.chords || []).join("  ·  ") || "—"}</div></div>`;
    h += `<div style="display:flex;flex-direction:column;justify-content:center"><span class="btn go" id="bToWrite">✦ Write parts &rarr;</span></div>`;
  } else {
    const on = (s.parts || []).filter(p => p.on);
    if (!on.length) h += `<div class="card"><div class="sub">Pick what to write on the left (counter-melody, bassline, 808...).</div></div>`;
    on.forEach(p => {
      const n = noteCount(p.vars[p.sel]);
      h += `<div class="card"><div class="pt"><span><i style="background:${PART_COL[p.kind]}"></i>${p.label}</span>` +
           (s.written ? `<div class="vars">${["A", "B", "C", "D"].map((l, i) => `<span class="${i === p.sel ? "on" : ""}" data-k="${p.kind}" data-v="${i}">${l}</span>`).join("")}</div>` : "") +
           `</div><div class="sub">${s.written ? n + " notes · click notes to keep them" : "not written yet"}</div></div>`;
    });
    h += `<div style="display:flex;flex-direction:column;gap:6px;justify-content:center"><span class="btn go" id="bWrite">✦ ${s.written ? "Write again" : "Write parts"}</span><span class="btn" id="bRedo" ${s.written ? "" : "disabled"}>↻ Redo the rest</span></div>`;
  }
  cards.innerHTML = h;
  cards.querySelectorAll(".vars span").forEach(e => e.onclick = () => act("select", +e.dataset.k, +e.dataset.v));
  if ($("bToWrite")) $("bToWrite").onclick = () => { act("tab", 1); if (!s.written) act("write"); };
  if ($("bWrite")) $("bWrite").onclick = () => act("write");
  if ($("bRedo")) $("bRedo").onclick = () => act("redo");

  // legend
  let lg = `<span><i style="background:${TEAL}"></i>from your sample</span>`;
  if (tab === 1 && s.written) (s.parts || []).filter(p => p.on).forEach(p => lg += `<span><i style="background:${PART_COL[p.kind]}"></i>${p.label.toLowerCase()}</span>`);
  if (tab === 1 && s.written) lg += `<span><i style="background:${GOLD}"></i>kept</span>`;
  $("legend").innerHTML = lg;
  drawAll();
}

// ── drawing ────────────────────────────────────────────────────────────────
function fitCanvas(c) {
  const r = c.getBoundingClientRect(), dpr = window.devicePixelRatio || 1;
  const w = Math.max(1, Math.round(r.width * dpr)), h = Math.max(1, Math.round(r.height * dpr));
  if (c.width !== w || c.height !== h) { c.width = w; c.height = h; }
  const g = c.getContext("2d");
  g.setTransform(w / (r.width / S), 0, 0, h / (r.height / S), 0, 0);
  return { g, W: r.width / S, H: r.height / S };
}
function pitchRange(lists) {
  let lo = 127, hi = 0;
  lists.forEach(l => (l || []).forEach(n => { lo = Math.min(lo, n[2]); hi = Math.max(hi, n[2]); }));
  if (lo > hi) { lo = 48; hi = 72; }
  lo -= 2; hi += 2;
  if (hi - lo < 24) { const c = (hi + lo) / 2; lo = Math.floor(c - 12); hi = Math.ceil(c + 12); }
  return [lo, hi];
}
let rollHits = [];
function drawAll() {
  if (!state) return;
  const s = state, L = Math.max(1, s.length || 16);
  // waveform + the sample's notes over it
  {
    const { g, W, H } = fitCanvas($("cWave"));
    g.clearRect(0, 0, W, H);
    const pk = s.peaks || [], secLen = (s.seconds || 1), loopSec = s.bpm ? L * 60 / s.bpm : secLen;
    const xOfSec = t => t / Math.max(secLen, loopSec) * W;
    g.fillStyle = "#3a6f66";
    pk.forEach((v, i) => { const x = i / pk.length * xOfSec(secLen), h = Math.max(1, v * (H * 0.42)); g.fillRect(x, H / 2 - h, Math.max(1, xOfSec(secLen) / pk.length - 0.6), h * 2); });
    if (s.bpm) {
      g.strokeStyle = "#2a2d3a"; g.lineWidth = 1;
      for (let b = 4; b < L; b += 4) { const x = xOfSec(b * 60 / s.bpm); g.beginPath(); g.moveTo(x, 0); g.lineTo(x, H); g.stroke(); }
      const [lo, hi] = pitchRange([s.notes]);
      g.fillStyle = TEAL; g.globalAlpha = 0.9;
      (s.notes || []).forEach(n => { const x = xOfSec(n[0] * 60 / s.bpm), w = Math.max(2, xOfSec(n[1] * 60 / s.bpm)), y = 24 + (hi - n[2]) / (hi - lo) * (H - 34); g.fillRect(x, y, w, 3); });
      g.globalAlpha = 1;
    }
    if (frame.beat >= 0 && s.bpm) { const x = xOfSec(frame.beat * 60 / s.bpm); g.fillStyle = "#fff"; g.fillRect(x, 0, 2, H); }
  }
  // piano roll
  {
    const { g, W, H } = fitCanvas($("cRoll"));
    g.clearRect(0, 0, W, H);
    const tab = s.tab || 0;
    const partLists = tab === 1 && s.written ? (s.parts || []).filter(p => p.on).map(p => ({ k: p.kind, n: p.vars[p.sel] || [] })) : [];
    const [lo, hi] = pitchRange([s.all, s.notes, ...partLists.map(p => p.n)]);
    const rows = hi - lo + 1, rh = (H - 22) / rows, top = 22;
    for (let r = 0; r < rows; r++) { const p = hi - r; g.fillStyle = [1, 3, 6, 8, 10].includes(p % 12) ? "#0f1016" : "#13141b"; g.fillRect(0, top + r * rh, W, rh); if (p % 12 === 0) { g.fillStyle = "#4a4e62"; g.font = "9px -apple-system"; g.fillText("C" + (p / 12 - 1), 4, top + r * rh + rh - 2); } }
    for (let b = 0; b <= L; b++) { const x = b / L * W; g.fillStyle = b % 4 ? "#1b1d27" : "#2a2d3a"; g.fillRect(x, top, 1, H - top); if (b % 4 === 0 && b < L) { g.fillStyle = "#4a4e62"; g.font = "10px -apple-system"; g.fillText(String(b / 4 + 1), x + 4, 14); } }
    const box = (n, col, alpha) => { g.globalAlpha = alpha; g.fillStyle = col; const x = n[0] / L * W, w = Math.max(3, n[1] / L * W - 2), y = top + (hi - n[2]) * rh; g.beginPath(); g.roundRect ? g.roundRect(x, y + 0.5, w, Math.max(3, rh - 1), 2) : g.rect(x, y, w, rh - 1); g.fill(); g.globalAlpha = 1; return { x, y, w, h: rh }; };
    (s.notes || []).forEach(n => box(n, TEAL, tab === 1 && s.written ? 0.28 : 0.95));
    rollHits = [];
    partLists.forEach(pl => pl.n.forEach((n, i) => { const r = box(n, n[4] ? GOLD : PART_COL[pl.k], 1); rollHits.push({ ...r, k: pl.k, i }); }));
    if (frame.beat >= 0) { const x = frame.beat / L * W; g.fillStyle = "#fff"; g.fillRect(x, top, 2, H - top); }
  }
}
$("roll").addEventListener("click", e => {
  if (!state || state.tab !== 1) return;
  const r = $("cRoll").getBoundingClientRect(), x = (e.clientX - r.left) / S, y = (e.clientY - r.top) / S;
  for (const h of rollHits) if (x >= h.x && x <= h.x + h.w && y >= h.y && y <= h.y + h.h) { act("lock", h.k, h.i); return; }
});

// ── from the plugin ────────────────────────────────────────────────────────
window.NFlip = {
  onState(s) { state = s; renderState(); },
  onParams(p) { Object.assign(params, p); renderControls(); },
  onFrame(f) { const moved = f.beat !== frame.beat; frame = f; if (moved) drawAll(); }
};

// ── demo data for a normal browser ─────────────────────────────────────────
const Demo = {
  call(name) {
    if (name === "ready") setTimeout(() => {
      const ch = [[57, 60, 64], [55, 59, 62], [53, 57, 60], [52, 56, 59]], notes = [];
      ch.forEach((c, b) => c.forEach(p => notes.push([b * 4, 3.8, p, 90, false])));
      const mel = [[0.5, 72], [1, 71], [1.5, 69], [3, 67], [4.5, 72], [5.25, 74], [6, 72], [8.5, 71], [9, 69], [9.5, 67], [11, 64], [12.5, 69], [13.5, 71], [14, 72]].map(([s, p], i) => [s, 0.5, p, 90, i < 2]);
      const bass = [[0, 45], [2, 52], [4, 43], [6, 50], [8, 41], [10, 48], [12, 40], [14, 47]].map(([s, p]) => [s, 1.5, p, 96, false]);
      NFlip.onParams({ readAs: 0, sensitivity: 55, minNote: 100, quantize: 50, snapKey: 1, genre: 3, busy: 45, answer: 1, avoidRange: 1, mix: 50, sound: 1, pCounter: 1, pBass: 1, p808: 0, pChords: 0, pHarmony: 0, pArp: 0 });
      NFlip.onState({ hasSample: true, file: "keys loop.wav", seconds: 10.2, bpm: 94, bpmFrom: "the sample", key: "A minor", keySure: true, length: 16, tab: 1, written: true,
        peaks: Array.from({ length: 400 }, (_, i) => 0.35 + 0.5 * Math.abs(Math.sin(i / 31)) * (0.6 + 0.4 * Math.sin(i / 7))),
        notes, all: notes, chords: ["Am", "G", "F", "E"],
        parts: [{ kind: 0, label: "Counter-melody", on: true, sel: 0, vars: [mel, [], [], []] }, { kind: 1, label: "Bassline", on: true, sel: 1, vars: [[], bass, [], []] },
                { kind: 2, label: "808", on: false, sel: 0, vars: [[], [], [], []] }, { kind: 3, label: "Chords under it", on: false, sel: 0, vars: [[], [], [], []] },
                { kind: 4, label: "Harmony", on: false, sel: 0, vars: [[], [], [], []] }, { kind: 5, label: "Arp", on: false, sel: 0, vars: [[], [], [], []] }] });
    }, 30);
    return {};
  }
};

applyScale();
renderControls();
native("ready");
