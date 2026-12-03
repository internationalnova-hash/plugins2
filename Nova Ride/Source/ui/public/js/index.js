import { getSliderState, getToggleState, getComboBoxState, getNativeFunction } from "./juce/index.js";

function hasNative() {
  return typeof window.__JUCE__ !== "undefined";
}

function callNative(name) {
  var args = Array.prototype.slice.call(arguments, 1);
  if (!hasNative()) return Promise.resolve(null);
  var fn = getNativeFunction(name);
  return fn.apply(null, args);
}

// ---------------------------------------------------------------------
// Stage scale-to-fit (same technique as Nova Bass/Nova Tape) - #app is a
// fixed 1024x640 design canvas, uniformly scaled via CSS transform to
// whatever size the actual window is, instead of reflowing/cutting off
// fixed-px controls. window.__novaRideScale is read by knob-drag math
// below to normalize pointer deltas back into design-space pixels.
(function () {
  var lastW = -1, lastH = -1;
  function fitStage() {
    var w = document.documentElement.clientWidth || window.innerWidth || 0;
    var h = document.documentElement.clientHeight || window.innerHeight || 0;
    if (w <= 0 || h <= 0) return;
    if (w === lastW && h === lastH) return;
    lastW = w; lastH = h;
    var scale = Math.min(w / 1024, h / 640);
    window.__novaRideScale = scale || 1;
    var stage = document.getElementById("app");
    if (stage) stage.style.transform = "scale(" + scale + ")";
  }
  fitStage();
  window.addEventListener("resize", fitStage);
  setInterval(fitStage, 300);
})();

// ---------------------------------------------------------------------
// Generic rotary knob wiring - drag vertically to change. Works against
// either a SliderState (continuous) or a ComboBoxState (discrete stops).
// ---------------------------------------------------------------------
function wireKnob(elId, opts) {
  var el = document.getElementById(elId);
  if (!el) return null;
  var dial = el.querySelector(".knobDial");
  var valueEl = document.getElementById(elId + "Value");

  // gold value arc around the knob (270 degrees, from the 7:30 position)
  var SVGNS = "http://www.w3.org/2000/svg";
  var arcSvg = document.createElementNS(SVGNS, "svg");
  arcSvg.setAttribute("class", "knobArc");
  arcSvg.setAttribute("viewBox", "0 0 100 100");
  function arcCircle(color) {
    var c = document.createElementNS(SVGNS, "circle");
    c.setAttribute("cx", "50"); c.setAttribute("cy", "50"); c.setAttribute("r", "47");
    c.setAttribute("fill", "none"); c.setAttribute("stroke", color); c.setAttribute("stroke-width", "2.4");
    c.setAttribute("stroke-linecap", "round");
    arcSvg.appendChild(c); return c;
  }
  var ARC_C = 2 * Math.PI * 47, ARC_LEN = 0.75 * ARC_C;
  arcCircle("#2a2a2e").setAttribute("stroke-dasharray", ARC_LEN + " " + ARC_C);
  var arcValue = arcCircle("#d4af6a");
  el.insertBefore(arcSvg, el.firstChild);

  var state = hasNative() ? (opts.kind === "combobox" ? getComboBoxState(opts.name) : getSliderState(opts.name)) : null;

  function numChoices() {
    return state && state.properties && state.properties.choices ? state.properties.choices.length : 1;
  }

  function currentNorm() {
    if (!state) return 0.5;
    if (opts.kind === "combobox") {
      var n = numChoices();
      return n > 1 ? state.getChoiceIndex() / (n - 1) : 0;
    }
    return state.getNormalisedValue();
  }

  function applyVisual() {
    var norm = Math.max(0, Math.min(1, currentNorm()));
    var angle = -135 + norm * 270;
    if (dial) dial.style.setProperty("--angle", angle + "deg");
    arcValue.setAttribute("stroke-dasharray", (ARC_LEN * norm) + " " + ARC_C);
    if (valueEl && opts.formatValue) valueEl.textContent = opts.formatValue(state, norm);
    if (opts.onChange) opts.onChange(state, norm);
  }

  if (state) {
    state.valueChangedEvent.addListener(applyVisual);
    setTimeout(applyVisual, 60);
  } else {
    applyVisual();
  }

  var dragging = false, startY = 0, startNorm = 0;
  var dragRangePx = opts.dragRangePx || 140;

  el.addEventListener("pointerdown", function (e) {
    dragging = true;
    startY = e.clientY;
    startNorm = currentNorm();
    try { el.setPointerCapture(e.pointerId); } catch (err) {}
    if (state && state.sliderDragStarted) state.sliderDragStarted();
  });
  el.addEventListener("pointermove", function (e) {
    if (!dragging || !state) return;
    var scale = window.__novaRideScale || 1;
    var deltaNorm = ((startY - e.clientY) / scale) / dragRangePx;
    var newNorm = Math.max(0, Math.min(1, startNorm + deltaNorm));
    if (opts.kind === "combobox") {
      var n = numChoices();
      state.setChoiceIndex(Math.round(newNorm * (n - 1)));
    } else {
      state.setNormalisedValue(newNorm);
    }
    applyVisual();
  });
  function endDrag() {
    if (!dragging) return;
    dragging = false;
    if (state && state.sliderDragEnded) state.sliderDragEnded();
  }
  el.addEventListener("pointerup", endDrag);
  el.addEventListener("pointercancel", endDrag);

  return { refresh: applyVisual, getState: function () { return state; } };
}

// ---------------------------------------------------------------------
// Toggle switches
// ---------------------------------------------------------------------
function wireToggle(elId, paramName, onChangeCb) {
  var el = document.getElementById(elId);
  if (!el) return;
  var state = hasNative() ? getToggleState(paramName) : null;

  function applyVisual() {
    var on = state ? state.getValue() : false;
    el.classList.toggle("on", !!on);
    if (onChangeCb) onChangeCb(!!on);
  }

  if (state) {
    state.valueChangedEvent.addListener(applyVisual);
    setTimeout(applyVisual, 60);
  }

  el.addEventListener("click", function () {
    if (!state) return;
    state.setValue(!state.getValue());
    applyVisual();
  });
}

// ---------------------------------------------------------------------
// Mode buttons (3-way, backed by a ComboBoxState)
// ---------------------------------------------------------------------
function wireModeButtons() {
  var buttons = Array.prototype.slice.call(document.querySelectorAll(".modeBtn"));
  var state = hasNative() ? getComboBoxState("mode") : null;

  function applyVisual() {
    var idx = state ? state.getChoiceIndex() : 0;
    buttons.forEach(function (b) {
      b.classList.toggle("active", parseInt(b.getAttribute("data-mode"), 10) === idx);
    });
  }

  if (state) {
    state.valueChangedEvent.addListener(applyVisual);
    setTimeout(applyVisual, 60);
  } else {
    applyVisual();
  }

  buttons.forEach(function (b) {
    b.addEventListener("click", function () {
      if (!state) return;
      state.setChoiceIndex(parseInt(b.getAttribute("data-mode"), 10));
      applyVisual();
    });
  });

  return { getState: function () { return state; }, refresh: applyVisual };
}

// ---------------------------------------------------------------------
// Fader / ride-history / meters - driven by real telemetry only.
//
// The fader sits on a FIXED absolute dB scale matching the TARGET knob's
// own range, not a scale centered on "zero correction". A dedicated
// faderTargetLine marks TARGET's current position on that scale, and the
// faderCap rides above/below it by the live correction amount - so pulling
// TARGET down visually pulls the fader's resting point down too, like a
// physical fader someone rode down to a quieter target.
// ---------------------------------------------------------------------
// The fader shows the live ride (gain correction) on a fixed +/-12 dB scale,
// 0 dB (no change) in the middle, like a hardware rider fader.
var RIDE_SCALE_DB = 12.0;
var RIDE_TICKS = [12, 6, 0, -6, -12];

function topPercentForRideDb(db) {
  var clamped = Math.max(-RIDE_SCALE_DB, Math.min(RIDE_SCALE_DB, db));
  return (RIDE_SCALE_DB - clamped) / (2 * RIDE_SCALE_DB) * 100;
}

function renderTicks() {
  var layer = document.getElementById("tickLayer");
  if (!layer) return;
  layer.innerHTML = "";
  RIDE_TICKS.forEach(function (t) {
    var div = document.createElement("div");
    if (t === 0) div.className = "z";
    div.style.top = topPercentForRideDb(t) + "%";
    div.textContent = t > 0 ? "+" + t : (t < 0 ? "\u2212" + (-t) : "0");
    layer.appendChild(div);
  });
}

function updateFaderPosition(correctionDb) {
  var cap = document.getElementById("faderCap");
  var fill = document.getElementById("faderFill");
  var top = topPercentForRideDb(correctionDb);
  if (cap) cap.style.top = top + "%";
  if (fill) { fill.style.top = Math.min(top, 50) + "%"; fill.style.bottom = (100 - Math.max(top, 50)) + "%"; }
}

function dbLabel(db) {
  if (db <= -60) return "-inf";
  return (db >= 0 ? "+" : "") + db.toFixed(1);
}

// Level meters: -48 .. +6 dB, red tint above -3 dB.
function updateMeter(barId, valueId, db) {
  var bar = document.getElementById(barId);
  var valueEl = document.getElementById(valueId);
  var pct = Math.max(0, Math.min(1, (db + 48) / 54));
  if (bar) { bar.style.height = (pct * 100) + "%"; bar.classList.toggle("hot", db > -3); }
  if (valueEl) valueEl.textContent = dbLabel(db);
}

window.updateRideTelemetry = function (data) {
  if (!data) return;

  updateFaderPosition(data.correctionDb);
  document.getElementById("faderCap").classList.toggle("riding", !!data.riding);

  var rideValueEl = document.getElementById("rideValue");
  var rideStateEl = document.getElementById("rideState");
  if (rideValueEl) rideValueEl.textContent = (data.correctionDb >= 0 ? "+" : "") + data.correctionDb.toFixed(1) + " dB";
  if (rideStateEl) {
    rideStateEl.textContent = data.riding ? "RIDING" : "HOLD";
    rideStateEl.classList.toggle("riding", !!data.riding);
  }

  updateMeter("inMeter", "inMeterValue", data.inDb);
  updateMeter("outMeter", "outMeterValue", data.outDb);


  var statusEl = document.getElementById("sidechainStatus");
  if (statusEl) {
    var text = "Not Connected";
    var active = false;
    if (data.sidechainConnected) {
      if (data.sidechainPresence > 0.5) { text = "Connected – Active"; active = true; }
      else { text = "Connected – Silent"; }
    }
    statusEl.textContent = text;
    statusEl.classList.toggle("active", active);
  }
};

// ---------------------------------------------------------------------
// Presets
// ---------------------------------------------------------------------
var presetNames = ["Default"];
var presetIndex = 0;

function refreshPresetLabel() {
  var el = document.getElementById("presetName");
  if (el) el.textContent = presetNames[presetIndex] || "Default";
}

function initPresets() {
  callNative("getPresets").then(function (result) {
    if (result && result.names) {
      presetNames = result.names;
      presetIndex = result.currentIndex || 0;
      refreshPresetLabel();
    }
  });

  document.getElementById("presetPrev").addEventListener("click", function () {
    presetIndex = (presetIndex - 1 + presetNames.length) % presetNames.length;
    callNative("applyPreset", presetIndex).then(function (result) {
      if (result && result.success) refreshPresetLabel();
    });
  });
  document.getElementById("presetNext").addEventListener("click", function () {
    presetIndex = (presetIndex + 1) % presetNames.length;
    callNative("applyPreset", presetIndex).then(function (result) {
      if (result && result.success) refreshPresetLabel();
    });
  });
}

// ---------------------------------------------------------------------
// Init
// ---------------------------------------------------------------------
function init() {

  wireKnob("knobTarget", {
    kind: "slider", name: "target",
    formatValue: function (state) { return (state ? state.getScaledValue() : -21).toFixed(1) + " dB"; }
  });

  wireKnob("knobRange", {
    kind: "combobox", name: "range",
    formatValue: function (state, norm) {
      var choices = state && state.properties.choices ? state.properties.choices : ["±6 dB"];
      var idx = state ? state.getChoiceIndex() : 1;
      return choices[idx] || "±6 dB";
    }
  });

  wireKnob("knobSpeed", {
    kind: "slider", name: "speed",
    formatValue: function (state) { return Math.round(state ? state.getScaledValue() : 50) + " %"; }
  });

  wireKnob("knobSensitivity", {
    kind: "slider", name: "sensitivity",
    formatValue: function (state) { return Math.round(state ? state.getScaledValue() : 50) + " %"; }
  });

  wireKnob("knobOutput", {
    kind: "slider", name: "output",
    formatValue: function (state) { var v = state ? state.getScaledValue() : 0; return (v >= 0 ? "+" : "") + v.toFixed(1) + " dB"; }
  });

  wireModeButtons();

  wireToggle("musicToggle", "music");
  wireToggle("writeToggle", "write", function (on) {
    document.getElementById("exportRideBtn").style.display = on ? "inline-block" : "none";
  });
  var bypassBtn = document.getElementById("bypassBtn");
  var bypassState = hasNative() ? getToggleState("bypass") : null;
  function refreshBypassVisual() {
    var on = bypassState ? bypassState.getValue() : false;
    bypassBtn.classList.toggle("on", !!on);
  }
  if (bypassState) {
    bypassState.valueChangedEvent.addListener(refreshBypassVisual);
    setTimeout(refreshBypassVisual, 60);
  }
  bypassBtn.addEventListener("click", function () {
    if (!bypassState) return;
    bypassState.setValue(!bypassState.getValue());
    refreshBypassVisual();
  });

  document.getElementById("exportRideBtn").addEventListener("click", function () {
    callNative("exportRideCsv");
  });

  initPresets();
  renderTicks();
  updateFaderPosition(0);
}

if (document.readyState === "loading")
  document.addEventListener("DOMContentLoaded", init);
else
  init();
