// Nova Swell UI: talks to the plugin through the JUCE web bridge.
const NATIVE_NAMES = ["getState", "setParam", "setProgram", "capture", "playCapture", "preview", "setHit", "bypass", "loadFile", "dropFile", "drag"];
const native = {};
const $ = (id) => document.getElementById(id);
let S = {};            // last full state
let L = {};            // live update
let P = {};            // params
let program = 0;
let lastRender = -1, lastCapture = -1;
const dragging = new Set();

// ── scaling ──
function fit() {
  const s = Math.min(innerWidth / 1100, innerHeight / 690);
  $("plugin").style.transform = `translate(-50%, -50%) scale(${s})`;
}
addEventListener("resize", fit);

function toast(t) { const e = $("toast"); e.textContent = t; e.classList.add("show"); clearTimeout(e._t); e._t = setTimeout(() => e.classList.remove("show"), 2600); }

// ── knobs ──
function fmt(k, v) {
  switch (k.dataset.fmt) {
    case "pct": return Math.round(v) + "%";
    case "ms": return Math.round(v) + " ms";
    case "db": return (v > 0 ? "+" : "") + v.toFixed(1) + " dB";
    case "hit": return v <= -59.5 ? "OFF" : (v > 0 ? "+" : "") + v.toFixed(1) + " dB";
    case "tone": return v < -20 ? "DARK" : v > 20 ? "BRIGHT" : v < -5 ? "WARM" : v > 5 ? "AIRY" : "NEUTRAL";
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
  const id = k.dataset.id, mn = +k.dataset.min, mx = +k.dataset.max;
  let y0 = 0, v0 = 0, down = false;
  k.addEventListener("pointerdown", (e) => { down = true; y0 = e.clientY; v0 = P[id]; k.setPointerCapture(e.pointerId); dragging.add(id); native.setParam(id, v0, "begin"); });
  k.addEventListener("pointermove", (e) => {
    if (!down) return;
    const fine = e.shiftKey ? 0.25 : 1;
    const v = Math.max(mn, Math.min(mx, v0 + (y0 - e.clientY) * (mx - mn) / 220 * fine));
    P[id] = v; renderKnob(k); native.setParam(id, v, "move");
  });
  const end = () => { if (!down) return; down = false; dragging.delete(id); native.setParam(id, P[id], "end"); };
  k.addEventListener("pointerup", end); k.addEventListener("pointercancel", end);
  k.addEventListener("dblclick", () => { P[id] = +k.dataset.def; renderKnob(k); native.setParam(id, P[id], "set"); });
  k.addEventListener("wheel", (e) => { e.preventDefault(); const v = Math.max(mn, Math.min(mx, P[id] - Math.sign(e.deltaY) * (mx - mn) / 100)); P[id] = v; renderKnob(k); native.setParam(id, v, "set"); }, { passive: false });
}

// ── segmented choices ──
function renderSegs() {
  document.querySelectorAll(".seg").forEach((s) => {
    const v = Math.round(P[s.dataset.id] ?? 0);
    s.querySelectorAll("button").forEach((b, i) => b.classList.toggle("on", i === v));
  });
  document.querySelectorAll("#mode button").forEach((b) => b.classList.toggle("on", +b.dataset.v === Math.round(P.mode ?? 0)));
}
function wireSegs() {
  document.querySelectorAll(".seg").forEach((s) => s.addEventListener("click", (e) => {
    const b = e.target.closest("button"); if (!b) return;
    const i = [...s.querySelectorAll("button")].indexOf(b);
    P[s.dataset.id] = i; renderSegs(); native.setParam(s.dataset.id, i, "set");
  }));
  $("mode").addEventListener("click", (e) => { const b = e.target.closest("button"); if (!b) return; P.mode = +b.dataset.v; renderSegs(); native.setParam("mode", P.mode, "set"); });
}

// ── display ──
const W = 1072, H = 196;
function lengthBeats(i) { return [1, 2, 4, 8][i] ?? 4; }
function tremBeats(i) { return [0, 0.5, 0.25, 0.125, 1 / 3][i] ?? 0; }
function drawDisplay() {
  const svg = $("disp");
  const sp = S.swellPeaks || [], hp = S.hitPeaks || [];
  $("empty").style.display = S.hasCapture ? "none" : "block";
  if (!sp.length) { svg.innerHTML = gridSvg(); return; }
  const swellW = W * 0.66, x0 = 18, mid = H / 2 - 6;
  const beats = lengthBeats(Math.round(P.length ?? 2));
  let parts = gridSvg(beats, x0, swellW);
  // swell body: mirrored peaks
  const n = sp.length, dx = swellW / n;
  let top = "", bot = "";
  for (let i = 0; i < n; i++) { const x = x0 + i * dx, h = sp[i] * (H * 0.42); top += `${i ? "L" : "M"}${x.toFixed(1)} ${(mid - h).toFixed(1)} `; bot = `L${x.toFixed(1)} ${(mid + h).toFixed(1)} ` + bot; }
  parts += `<defs><linearGradient id="sw" x1="0" x2="1"><stop offset="0" stop-color="#3b7bff" stop-opacity=".15"/><stop offset=".7" stop-color="#59d7ff" stop-opacity=".7"/><stop offset="1" stop-color="#d6f7ff"/></linearGradient>
    <linearGradient id="ht" x1="0" x2="1"><stop offset="0" stop-color="#ffe08f"/><stop offset="1" stop-color="#ff8a16" stop-opacity=".25"/></linearGradient>
    <filter id="gl"><feGaussianBlur stdDeviation="3" result="b"/><feMerge><feMergeNode in="b"/><feMergeNode in="SourceGraphic"/></feMerge></filter></defs>`;
  parts += `<path d="${top}${bot}Z" fill="url(#sw)" filter="url(#gl)"/>` + tremSvg(beats, x0, swellW);
  // curve guide
  const c = Math.round(P.curve ?? 1), pw = c === 0 ? 0.75 : c === 1 ? 1.8 : 4;
  let cp = "";
  for (let i = 0; i <= 40; i++) { const t = i / 40; cp += `${i ? "L" : "M"}${(x0 + t * swellW).toFixed(1)} ${(mid + H * 0.36 - Math.pow(t, pw) * H * 0.72).toFixed(1)} `; }
  parts += `<path d="${cp}" stroke="#ffcf6a" stroke-width="1.8" fill="none" stroke-dasharray="5 5" opacity=".85"/>`;
  // the hit
  const hx = x0 + swellW;
  parts += `<line x1="${hx}" y1="8" x2="${hx}" y2="${H - 10}" stroke="#ffbd4a" stroke-width="2.5" filter="url(#gl)"/>`;
  const hn = hp.length, hw = W - hx - 20, hdx = hw / Math.max(1, hn);
  if (P.hit > -59.5) for (let i = 0; i < hn; i++) { const h = hp[i] * H * 0.38; parts += `<rect x="${(hx + 4 + i * hdx).toFixed(1)}" y="${(mid - h).toFixed(1)}" width="${Math.max(1, hdx - 2).toFixed(1)}" height="${(2 * h).toFixed(1)}" rx="1.5" fill="url(#ht)"/>`; }
  parts += `<text x="${hx + 8}" y="${H - 14}" fill="#ffd27a" font-size="11" font-weight="800" letter-spacing="2">THE HIT</text>`;
  // playhead while previewing
  if (L.preview && S.fileSeconds) {
    const t = (L.playPos || 0) * S.fileSeconds;
    const x = t <= S.swellSeconds ? x0 + (t / S.swellSeconds) * swellW : hx + ((t - S.swellSeconds) / Math.max(0.01, S.fileSeconds - S.swellSeconds)) * hw;
    parts += `<line x1="${x}" y1="0" x2="${x}" y2="${H}" stroke="#fff" stroke-opacity=".7"/><polygon points="${x - 6},0 ${x + 6},0 ${x},8" fill="#fff"/>`;
  }
  svg.innerHTML = parts;
  // drag-card thumbnail
  let tp = "";
  for (let i = 0; i < n; i += 4) { const x = 2 + (i / n) * 52, h = sp[i] * 16; tp += `<rect x="${x.toFixed(1)}" y="${(19 - h).toFixed(1)}" width="1.6" height="${(2 * h + 0.5).toFixed(1)}" fill="#59d7ff"/>`; }
  $("thumb").innerHTML = tp + `<rect x="55" y="5" width="3" height="28" fill="#ffbd4a"/>`;
}
function gridSvg(beats = 4, x0 = 18, swellW = W * 0.66) {
  let g = "";
  for (let b = 0; b <= beats; b++) {
    const x = x0 + (b / beats) * swellW;
    g += `<line x1="${x}" y1="0" x2="${x}" y2="${H}" stroke="rgba(120,150,220,${b % 4 === 0 ? 0.16 : 0.07})"/>`;
    if (b < beats) g += `<text x="${x + 4}" y="${H - 8}" fill="#4f5b77" font-size="9" font-weight="700" letter-spacing="1.5">${b % 4 === 0 ? "BAR " + (b / 4 + 1) : "BEAT " + ((b % 4) + 1)}</text>`;
  }
  return g;
}
function tremSvg(beats, x0, swellW) {
  const t = tremBeats(Math.round(P.tremolo ?? 0));
  if (!(t > 0)) return "";
  let g = "";
  const steps = Math.round(beats / t);
  for (let s = 0; s < steps; s++) { const x = x0 + ((s + 0.5) / steps) * swellW; g += `<rect x="${x.toFixed(1)}" y="0" width="${(swellW / steps / 2).toFixed(1)}" height="${H}" fill="rgba(1,4,11,${((P.depth ?? 60) / 125).toFixed(2)})"/>`; }
  return g;
}
function drawStrip() {
  const cp = S.capturePeaks || [];
  let s = "";
  const n = cp.length;
  for (let i = 0; i < n; i++) { const x = (i / n) * 1000, h = cp[i] * 17; s += `<rect x="${x.toFixed(1)}" y="${(20 - h).toFixed(1)}" width="${(1000 / n - 1).toFixed(1)}" height="${(2 * h + 0.5).toFixed(1)}" fill="${i / n >= (S.hit || 0) ? "#ffbd4a" : "#5d6a88"}"/>`; }
  if (n) { const hx = (S.hit || 0) * 1000; s += `<line x1="${hx}" y1="0" x2="${hx}" y2="40" stroke="#ffbd4a" stroke-width="3"/>`; }
  $("strip").innerHTML = s;
}
function wireStrip() {
  const box = $("stripBox");
  let down = false;
  const at = (e) => { const r = box.getBoundingClientRect(); return Math.max(0, Math.min(1, (e.clientX - r.left) / r.width)); };
  box.addEventListener("pointerdown", (e) => { if (!S.hasCapture) return; down = true; box.setPointerCapture(e.pointerId); S.hit = at(e); drawStrip(); });
  box.addEventListener("pointermove", (e) => { if (!down) return; S.hit = at(e); drawStrip(); });
  box.addEventListener("pointerup", () => { if (!down) return; down = false; native.setHit(S.hit); toast("Hit moved: re-rendering the swell"); });
}

// ── state ──
function renderAll() {
  document.querySelectorAll(".k").forEach(renderKnob);
  renderSegs();
  $("pnameTxt").textContent = (S.presets || [])[program] || "—";
  $("plist").innerHTML = (S.presets || []).map((n, i) => `<div data-i="${i}" class="${i === program ? "on" : ""}">${n}</div>`).join("");
  drawDisplay(); drawStrip();
  const ok = !!(S.swellPeaks && S.swellPeaks.length);
  $("drag").classList.toggle("off", !ok);
  $("prevBtn").disabled = !ok; $("playCapBtn").disabled = !S.hasCapture;
  if (ok) $("swl").textContent = `${(S.swellSeconds || 0).toFixed(2)} s`;
}
async function refresh() {
  S = await native.getState();
  P = { ...S.params };
  program = S.program || 0;
  renderAll();
}

window.novaSwellUpdate = (u) => {
  L = u;
  for (const [k, v] of Object.entries(u.params || {})) if (!dragging.has(k)) P[k] = v;
  if (u.program !== program) { program = u.program; $("pnameTxt").textContent = (S.presets || [])[program] || "—"; }
  $("bpm").textContent = u.hostBpm ? u.hostBpm.toFixed(1) : "—";
  $("power").classList.toggle("off", !!u.bypass);
  const led = $("led"), st = $("status"), cb = $("capBtn"), ct = $("capTxt");
  cb.classList.toggle("armed", u.capture === 1); cb.classList.toggle("recording", u.capture === 2);
  if (u.capture === 1) { led.className = "led rec"; st.textContent = "ARMED · PLAY YOUR SOUND"; ct.textContent = "WAITING…"; }
  else if (u.capture === 2) { led.className = "led rec"; st.textContent = "CAPTURING…"; ct.textContent = "STOP"; }
  else { led.className = S.hasCapture ? "led ok" : "led"; st.textContent = u.error ? u.error.toUpperCase() : S.hasCapture ? "CAPTURED · READY" : "READY"; ct.textContent = S.hasCapture ? "RECAPTURE" : "CAPTURE"; }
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
    const peaks = Array.from({ length: 160 }, (_, i) => Math.pow(i / 160, 1.8) * (0.6 + 0.4 * Math.random()));
    const fake = { presets: ["Vocal · Hook Riser", "Vocal · Ghost Whisper"], program: 0, params: { mode: 0, length: 2, curve: 1, size: 72, tone: 10, width: 120, gap: 40, hit: -3, tremolo: 2, depth: 60, duck: 20, output: 0 }, hasCapture: true,
      capturePeaks: Array.from({ length: 220 }, (_, i) => i < 30 ? 0.02 : Math.max(0.05, Math.exp(-(i - 30) / 70))), hit: 0.13, swellPeaks: peaks, hitPeaks: Array.from({ length: 40 }, (_, i) => Math.exp(-i / 14)), swellSeconds: 2.61, fileSeconds: 4.1 };
    for (const n of NATIVE_NAMES) native[n] = async () => (n === "getState" || n === "setProgram" ? fake : {});
    setTimeout(() => window.novaSwellUpdate({ capture: 0, hostBpm: 92, params: fake.params, renderVersion: 0, captureVersion: 0, program: 0 }), 50);
  }
  wire();
  await refresh();
})();
