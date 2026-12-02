// Nova Stutter UI: talks to the plugin through the JUCE web bridge.
const NATIVE_NAMES = ["getState", "setParam", "setProgram", "capture", "playCapture", "preview", "selectWord", "setSelection", "bypass", "loadFile", "dropFile", "drag"];
const native = {};
const $ = (id) => document.getElementById(id);
let S = {};            // last full state
let L = {};            // live update
let P = {};            // params
let program = 0;
let lastRender = -1, lastCapture = -1;
const dragging = new Set();
const PW = 1100, PH = 720;

function fit() {
  const s = Math.min(innerWidth / PW, innerHeight / PH);
  $("plugin").style.transform = `translate(-50%, -50%) scale(${s})`;
}
addEventListener("resize", fit);
function toast(t) { const e = $("toast"); e.textContent = t; e.classList.add("show"); clearTimeout(e._t); e._t = setTimeout(() => e.classList.remove("show"), 2600); }

// ── knobs ──
function fmt(k, v) {
  switch (k.dataset.fmt) {
    case "pct": return Math.round(v) + "%";
    case "int": return String(Math.round(v)) + "×";
    case "st": return v === 0 ? "FLAT" : (v > 0 ? "+" : "") + Math.round(v) + " st";
    case "db": return (v > 0 ? "+" : "") + v.toFixed(1) + " dB";
  }
  return String(v);
}
function renderKnob(k) {
  const id = k.dataset.id, mn = +k.dataset.min, mx = +k.dataset.max;
  const v = P[id] ?? +k.dataset.def;
  const n = (v - mn) / (mx - mn);
  k.querySelector(".ring").style.setProperty("--v", n.toFixed(4));
  k.querySelector(".cap").style.setProperty("--v", n.toFixed(4));
  k.querySelector(".kval").textContent = fmt(k, v);
}
function wireKnob(k) {
  const id = k.dataset.id, mn = +k.dataset.min, mx = +k.dataset.max, step = +(k.dataset.step || 0);
  const snap = (v) => { v = Math.max(mn, Math.min(mx, v)); return step ? Math.round(v / step) * step : v; };
  let y0 = 0, v0 = 0, down = false;
  k.addEventListener("pointerdown", (e) => { down = true; y0 = e.clientY; v0 = P[id]; k.setPointerCapture(e.pointerId); dragging.add(id); native.setParam(id, v0, "begin"); });
  k.addEventListener("pointermove", (e) => {
    if (!down) return;
    const fine = e.shiftKey ? 0.25 : 1;
    const v = snap(v0 + (y0 - e.clientY) * (mx - mn) / 220 * fine);
    if (v === P[id]) return;
    P[id] = v; renderKnob(k); native.setParam(id, v, "move"); drawLane();
  });
  const end = () => { if (!down) return; down = false; dragging.delete(id); native.setParam(id, P[id], "end"); };
  k.addEventListener("pointerup", end); k.addEventListener("pointercancel", end);
  k.addEventListener("dblclick", () => { P[id] = +k.dataset.def; renderKnob(k); native.setParam(id, P[id], "set"); });
  k.addEventListener("wheel", (e) => {
    e.preventDefault();
    const d = step ? step : (mx - mn) / 100;
    P[id] = snap(P[id] - Math.sign(e.deltaY) * d); renderKnob(k); native.setParam(id, P[id], "set");
  }, { passive: false });
}

// ── segments, mode, toggles ──
function renderSegs() {
  document.querySelectorAll(".seg").forEach((s) => {
    const v = Math.round(P[s.dataset.id] ?? 0);
    s.querySelectorAll("button").forEach((b, i) => b.classList.toggle("on", i === v));
  });
  document.querySelectorAll("#mode button").forEach((b) => b.classList.toggle("on", +b.dataset.v === Math.round(P.mode ?? 0)));
  document.querySelectorAll("#tog button").forEach((b) => b.classList.toggle("on", (P[b.dataset.id] ?? 0) > 0.5));
  $("click").classList.toggle("on", (P.click ?? 1) > 0.5);
}
function wireSegs() {
  document.querySelectorAll(".seg").forEach((s) => s.addEventListener("click", (e) => {
    const b = e.target.closest("button"); if (!b) return;
    const i = [...s.querySelectorAll("button")].indexOf(b);
    P[s.dataset.id] = i; renderSegs(); native.setParam(s.dataset.id, i, "set");
  }));
  $("mode").addEventListener("click", (e) => { const b = e.target.closest("button"); if (!b) return; P.mode = +b.dataset.v; renderSegs(); native.setParam("mode", P.mode, "set"); });
  $("tog").addEventListener("click", (e) => {
    const b = e.target.closest("button"); if (!b) return;
    const id = b.dataset.id; P[id] = (P[id] ?? 0) > 0.5 ? 0 : 1; renderSegs(); native.setParam(id, P[id], "set");
  });
  $("click").addEventListener("click", () => { P.click = (P.click ?? 1) > 0.5 ? 0 : 1; renderSegs(); native.setParam("click", P.click, "set"); });
}

// ── display: the rendered stutter over a beat grid ──
const W = 1072, H = 150;
function beatSec() { return 60 / (S.renderBpm || L.hostBpm || 120); }
function drawDisplay() {
  const svg = $("disp");
  const rp = S.renderPeaks || [];
  $("empty").style.display = S.hasCapture ? "none" : "block";
  const lead = S.leadIn || 0, total = (S.total || 0) + lead;
  if (!rp.length || !(total > 0)) { svg.innerHTML = ""; return; }
  const x0 = 14, w = W - 28, mid = H / 2 + 4, b = beatSec();
  const tx = (t) => x0 + ((t + lead) / total) * w;
  let g = `<defs><linearGradient id="st" x1="0" x2="1"><stop offset="0" stop-color="#ffcf6a"/><stop offset="1" stop-color="#ff8a16"/></linearGradient>
    <filter id="gl"><feGaussianBlur stdDeviation="2.5" result="b"/><feMerge><feMergeNode in="b"/><feMergeNode in="SourceGraphic"/></feMerge></filter></defs>`;
  for (let k = 0, t = 0; t <= S.total + 1e-6; k++, t = k * b) {
    const x = tx(t);
    g += `<line x1="${x}" y1="34" x2="${x}" y2="${H}" stroke="rgba(120,150,220,${k % 4 === 0 ? 0.18 : 0.07})"/>`;
    if (t < S.total - 0.05) g += `<text x="${x + 4}" y="${H - 6}" fill="#4f5b77" font-size="9" font-weight="700" letter-spacing="1.5">${k % 4 === 0 ? "BAR " + (k / 4 + 1) : "BEAT " + ((k % 4) + 1)}</text>`;
  }
  if (lead > 0) g += `<rect x="${x0}" y="34" width="${tx(0) - x0}" height="${H - 34}" fill="rgba(89,215,255,.06)"/><text x="${x0 + 4}" y="46" fill="#59d7ff" font-size="9" font-weight="800" letter-spacing="2">SWELL IN</text>`;
  const n = rp.length, dx = w / n;
  for (let i = 0; i < n; i++) {
    const h = Math.max(0.5, rp[i] * (H * 0.36));
    g += `<rect x="${(x0 + i * dx).toFixed(1)}" y="${(mid - h).toFixed(1)}" width="${Math.max(1, dx - 1.5).toFixed(1)}" height="${(2 * h).toFixed(1)}" rx="1" fill="url(#st)" opacity=".9"/>`;
  }
  if (S.wordLength > 0) {
    const x = tx(S.wordAt);
    g += `<line x1="${x}" y1="30" x2="${x}" y2="${H - 14}" stroke="#ff5fa8" stroke-width="2" filter="url(#gl)"/><text x="${x + 6}" y="44" fill="#ffb0d6" font-size="10" font-weight="800" letter-spacing="2">THE WORD</text>`;
  }
  if (L.preview) {
    const x = x0 + (L.playPos || 0) * w;
    g += `<line x1="${x}" y1="0" x2="${x}" y2="${H}" stroke="#fff" stroke-opacity=".7"/><polygon points="${x - 6},0 ${x + 6},0 ${x},8" fill="#fff"/>`;
  }
  svg.innerHTML = g;
  let tp = "";
  for (let i = 0; i < n; i += 2) { const x = 2 + (i / n) * 72, h = rp[i] * 16; tp += `<rect x="${x.toFixed(1)}" y="${(19 - h).toFixed(1)}" width="1.4" height="${(2 * h + 0.5).toFixed(1)}" fill="#ffbd4a"/>`; }
  $("thumb").innerHTML = tp;
}

// ── pattern lane: one block per repeat, height = level, tint = pitch ──
function drawLane() {
  const st = S.steps || [], lead = S.leadIn || 0, total = (S.total || 0) + lead;
  if (!st.length || !(total > 0)) { $("lane").innerHTML = `<text x="500" y="31" text-anchor="middle" fill="#4f5b77" font-size="11" font-weight="700" letter-spacing="3">THE PATTERN SHOWS HERE</text>`; return; }
  const tx = (t) => ((t + lead) / total) * 1000;
  const gate = (P.gate ?? 70) / 100;
  let g = "";
  st.forEach(([s, len, gain, pitch, pan], i) => {
    const x = tx(s), w = Math.max(1.5, tx(s + len * gate) - x - 1), h = 8 + 36 * Math.min(1, gain);
    const hue = pitch > 0.05 ? 330 : pitch < -0.05 ? 200 : 38;
    g += `<rect x="${x.toFixed(1)}" y="${(48 - h).toFixed(1)}" width="${w.toFixed(1)}" height="${h.toFixed(1)}" rx="2" fill="hsl(${hue} 95% ${58 + Math.min(20, Math.abs(pitch) * 2)}%)" opacity="${0.55 + 0.45 * Math.min(1, gain)}"/>`;
    if (Math.abs(pan) > 0.05) g += `<circle cx="${(x + w / 2).toFixed(1)}" cy="6" r="2" fill="${pan < 0 ? "#59d7ff" : "#ff5fa8"}"/>`;
  });
  if (S.wordLength > 0) { const x = tx(S.wordAt); g += `<rect x="${x.toFixed(1)}" y="4" width="${Math.max(3, tx(S.wordAt + S.wordLength) - x).toFixed(1)}" height="44" rx="3" fill="rgba(255,95,168,.22)" stroke="#ff5fa8"/>`; }
  $("lane").innerHTML = g;
}

// ── capture strip: words you can click, the selection you can trim ──
let selDrag = null;   // { edge: 0|1 }
function drawStrip() {
  const cp = S.capturePeaks || [], ws = S.words || [], sel = S.selection || [0, 0];
  const n = cp.length;
  let s = "";
  ws.forEach(([a, b], i) => { s += `<rect x="${a * 1000}" y="2" width="${(b - a) * 1000}" height="36" rx="3" fill="${i === S.selected ? "rgba(255,189,74,.10)" : "rgba(120,150,220,.07)"}"/>`; });
  for (let i = 0; i < n; i++) {
    const f = i / n, x = f * 1000, h = cp[i] * 17;
    const inSel = f >= sel[0] && f <= sel[1];
    s += `<rect x="${x.toFixed(1)}" y="${(20 - h).toFixed(1)}" width="${(1000 / n - 1).toFixed(1)}" height="${(2 * h + 0.5).toFixed(1)}" fill="${inSel ? "#ffbd4a" : "#5d6a88"}"/>`;
  }
  if (n && sel[1] > sel[0]) for (const e of sel) s += `<line x1="${e * 1000}" y1="0" x2="${e * 1000}" y2="40" stroke="#ffbd4a" stroke-width="3"/>`;
  $("strip").innerHTML = s;
}
function wireStrip() {
  const box = $("stripBox");
  const at = (e) => { const r = box.getBoundingClientRect(); return Math.max(0, Math.min(1, (e.clientX - r.left) / r.width)); };
  box.addEventListener("pointerdown", async (e) => {
    if (!S.hasCapture) return;
    const f = at(e), sel = S.selection || [0, 0], r = box.getBoundingClientRect(), tol = 8 / r.width;
    if (Math.abs(f - sel[0]) < tol || Math.abs(f - sel[1]) < tol) {
      selDrag = { edge: Math.abs(f - sel[0]) < Math.abs(f - sel[1]) ? 0 : 1 };
      box.setPointerCapture(e.pointerId);
      return;
    }
    const i = (S.words || []).findIndex(([a, b]) => f >= a - 0.005 && f <= b + 0.005);
    if (i >= 0 && i !== S.selected) { S = await native.selectWord(i); P = { ...P, ...(S.params || {}) }; renderAll(); toast(`Word ${i + 1} picked`); }
  });
  box.addEventListener("pointermove", (e) => {
    if (!selDrag) { const f = at(e), sel = S.selection || [0, 0], r = box.getBoundingClientRect(), tol = 8 / r.width; box.style.cursor = (Math.abs(f - sel[0]) < tol || Math.abs(f - sel[1]) < tol) ? "ew-resize" : "pointer"; return; }
    const f = at(e), sel = [...S.selection];
    if (selDrag.edge === 0) sel[0] = Math.min(f, sel[1] - 0.01); else sel[1] = Math.max(f, sel[0] + 0.01);
    S.selection = sel; drawStrip();
  });
  const end = () => { if (!selDrag) return; selDrag = null; native.setSelection(S.selection[0], S.selection[1]); };
  box.addEventListener("pointerup", end); box.addEventListener("pointercancel", end);
}

// ── state ──
function renderAll() {
  document.querySelectorAll(".k").forEach(renderKnob);
  renderSegs();
  $("pnameTxt").textContent = (S.presets || [])[program] || "—";
  $("plist").innerHTML = (S.presets || []).map((n, i) => `<div data-i="${i}" class="${i === program ? "on" : ""}">${n}</div>`).join("");
  drawDisplay(); drawLane(); drawStrip();
  const ok = !!(S.renderPeaks && S.renderPeaks.length);
  $("drag").classList.toggle("off", !ok);
  $("prevBtn").disabled = !ok; $("playCapBtn").disabled = !S.hasCapture;
  $("wlen").textContent = S.hasCapture && S.words && S.words.length ? `${(S.selected ?? 0) + 1}/${S.words.length} · ${(S.selectionSeconds || 0).toFixed(2)} s` : "—";
  $("dragName").textContent = S.leadIn > 0 ? "1 beat lead-in, then the downbeat" : "starts on the downbeat";
}
async function refresh() {
  S = await native.getState();
  P = { ...S.params };
  program = S.program || 0;
  renderAll();
}

window.novaStutterUpdate = (u) => {
  L = u;
  for (const [k, v] of Object.entries(u.params || {})) if (!dragging.has(k)) P[k] = v;
  if (u.program !== program) { program = u.program; $("pnameTxt").textContent = (S.presets || [])[program] || "—"; }
  $("bpm").textContent = u.hostBpm ? u.hostBpm.toFixed(1) : "—";
  $("power").classList.toggle("off", !!u.bypass);
  const led = $("led"), st = $("status"), cb = $("capBtn"), ct = $("capTxt");
  cb.classList.toggle("armed", u.capture === 1); cb.classList.toggle("recording", u.capture === 2);
  if (u.capture === 1) { led.className = "led rec"; st.textContent = "ARMED · PLAY YOUR VOCAL"; ct.textContent = "WAITING…"; }
  else if (u.capture === 2) { led.className = "led rec"; st.textContent = "CAPTURING…"; ct.textContent = "STOP"; }
  else { led.className = S.hasCapture ? "led ok" : "led"; st.textContent = u.error ? u.error.toUpperCase() : S.hasCapture ? `${(S.words || []).length} WORDS FOUND · CLICK ONE` : "READY"; ct.textContent = S.hasCapture ? "RECAPTURE" : "CAPTURE"; }
  $("prevBtn").textContent = u.preview ? "■ STOP" : "▶ PREVIEW";
  $("playCapBtn").textContent = u.playCapture ? "■ STOP" : "▶ CAPTURE";
  if (u.renderVersion !== lastRender || u.captureVersion !== lastCapture) { lastRender = u.renderVersion; lastCapture = u.captureVersion; refresh(); }
  else { document.querySelectorAll(".k").forEach(renderKnob); renderSegs(); if (u.preview) drawDisplay(); }
};

// ── wiring ──
function startDragOnMove(elm, fn) {
  let x0 = 0, y0 = 0, down = false;
  elm.addEventListener("pointerdown", (e) => { down = true; x0 = e.clientX; y0 = e.clientY; e.preventDefault(); });
  elm.addEventListener("pointermove", (e) => { if (!down || Math.hypot(e.clientX - x0, e.clientY - y0) < 5) return; down = false; fn(); });
  elm.addEventListener("pointerup", () => { if (down) { down = false; fn(); } });
}
async function fileToBase64(file) {
  const buf = new Uint8Array(await file.arrayBuffer());
  let bin = "";
  for (let i = 0; i < buf.length; i += 0x8000) bin += String.fromCharCode.apply(null, buf.subarray(i, i + 0x8000));
  return btoa(bin);
}
function wire() {
  document.querySelectorAll(".k").forEach(wireKnob);
  wireSegs(); wireStrip();
  $("capBtn").addEventListener("click", () => native.capture());
  $("prevBtn").addEventListener("click", () => native.preview(!L.preview));
  $("playCapBtn").addEventListener("click", () => native.playCapture(!L.playCapture));
  $("power").addEventListener("click", () => native.bypass(!L.bypass));
  startDragOnMove($("drag"), async () => {
    if ($("drag").classList.contains("off")) return;
    const r = await native.drag();
    if (r && r.error) toast(r.error);
    else if (r) { $("dragName").textContent = r.name; if (!r.dragged) toast("Your DAW didn't take the drag: the WAV is shown in Finder, drag it from there"); }
  });
  const choose = async (i) => { const n = (S.presets || []).length; if (!n) return; program = (i + n) % n; S = await native.setProgram(program); P = { ...S.params }; renderAll(); };
  $("prev").addEventListener("click", () => choose(program - 1));
  $("next").addEventListener("click", () => choose(program + 1));
  $("pname").addEventListener("click", () => $("plist").classList.toggle("open"));
  $("plist").addEventListener("click", (e) => { const d = e.target.closest("div[data-i]"); if (d) { choose(+d.dataset.i); $("plist").classList.remove("open"); } });
  document.addEventListener("click", (e) => { if (!$("pname").contains(e.target) && !$("plist").contains(e.target)) $("plist").classList.remove("open"); });
  const scr = $("screen");
  scr.addEventListener("dragover", (e) => { e.preventDefault(); scr.classList.add("drop"); });
  scr.addEventListener("dragleave", () => scr.classList.remove("drop"));
  scr.addEventListener("drop", async (e) => {
    e.preventDefault(); scr.classList.remove("drop");
    const f = e.dataTransfer.files[0]; if (!f) return;
    toast("Loading " + f.name + "…");
    const ok = await native.dropFile(await fileToBase64(f), f.name);
    if (!ok) toast("Couldn't read that file");
  });
  scr.addEventListener("dblclick", (e) => { if (!S.hasCapture && !e.target.closest(".strip")) native.loadFile(); });
}

// ── boot ──
(async () => {
  fit();
  try {
    if (!window.__JUCE__) throw new Error("no plugin");
    const { getNativeFunction } = await import("./juce/index.js");
    for (const n of NATIVE_NAMES) native[n] = getNativeFunction(n);
    await native.getState();
  } catch {
    // Browser preview without the plugin: fake data so the layout can be checked.
    const b = 0.5, steps = [];
    for (let i = 0; i < 12; i++) steps.push([i * b / 2 * Math.pow(0.97, i), b / 2 * Math.pow(0.94, i), 0.4 + 0.6 * i / 11, i * 5 / 11, i % 2 ? 0.6 : -0.6]);
    const fake = { presets: ["Trap Roll · Pitch Up", "Classic Stutter", "Phone Hook"], program: 0,
      params: { mode: 1, rate: 3, repeats: 12, accel: 70, gate: 70, fadein: 40, pitch: 5, pan: 60, filter: 1, phone: 0, chorus: 0, swell: 0, tape: 0, output: 0, click: 1 },
      hasCapture: true, capturePeaks: Array.from({ length: 260 }, (_, i) => { const w = Math.floor(i / 52); return (i % 52) < 34 && i > 10 ? 0.3 + 0.5 * Math.abs(Math.sin(i * 0.4 + w)) : 0.01; }),
      words: [[0.04, 0.13], [0.2, 0.33], [0.4, 0.53], [0.6, 0.73], [0.8, 0.93]], selected: 1, selection: [0.2, 0.33], selectionSeconds: 0.41,
      steps, wordAt: 3, wordLength: 0.4, total: 3.5, leadIn: 0, renderBpm: 120,
      renderPeaks: Array.from({ length: 120 }, (_, i) => (i < 102 ? (i % 8 < 5 ? 0.35 + 0.5 * i / 102 : 0.02) : 0.8 * Math.exp(-(i - 102) / 8))) };
    for (const n of NATIVE_NAMES) native[n] = async () => (n === "getState" || n === "setProgram" || n === "selectWord" ? fake : {});
    setTimeout(() => window.novaStutterUpdate({ capture: 0, hostBpm: 120, params: fake.params, renderVersion: 0, captureVersion: 0, program: 0 }), 50);
  }
  wire();
  await refresh();
})();
