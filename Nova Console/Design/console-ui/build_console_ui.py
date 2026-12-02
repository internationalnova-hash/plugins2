#!/usr/bin/env python3
"""Builds Nova Console's plugin UI (Source/ui/public/index.html) from the approved
console-strip mockup's styles, with real parameter bindings, presets, A/B and meters."""
import re, sys, pathlib

root = pathlib.Path.home() / "Nova/plugins2"
mock = (root / "_mockups/nova-console-strip.html").read_text()
css = mock[mock.index("<style>") + 7: mock.index("</style>")]
css = css.replace("console-assets/faceplate.jpg", "console/strip-faceplate.jpg").replace("console-assets/", "console/")
css = re.sub(r"\n  \.note\{[^}]*\}\n  \.note b\{[^}]*\}", "", css)
css = css.replace("body{display:grid;place-items:center;padding:28px}", "")
css = css.replace("html,body{background:#17181b;", "html,body{background:#1b1c1f;overflow:hidden;")

extra_css = """
  *{-webkit-user-select:none!important;user-select:none!important;-webkit-touch-callout:none}
  ::selection{background:transparent}
  /* plugin window: the 1580x? strip scales to fit the editor */
  #stage{position:absolute;left:0;top:0;transform-origin:0 0}
  .plugin{border-radius:0;box-shadow:none}
  .k .val{bottom:-2px}
  .bar{position:relative;z-index:100}
  .logo span{white-space:nowrap}
  /* brighter panel + knobs in the plugin's web view (it renders a touch darker than Chrome) */
  .plugin{background:linear-gradient(180deg,rgba(255,255,255,.13),rgba(255,255,255,.03) 60%,rgba(0,0,0,.06)),url(console/strip-faceplate.jpg)!important;background-size:100% 100%,512px 512px!important}
  .rimimg,.capimg{filter:brightness(1.02) contrast(1.04)!important}
  /* same condensed console lettering as the mockup */
  html,body{font-family:"Helvetica Neue","HelveticaNeue-CondensedBold","Arial Narrow",Arial,sans-serif;font-stretch:condensed}
  .strip{position:relative;z-index:1}
  .pn{cursor:pointer;position:relative;white-space:nowrap;overflow:visible}
  .chip .pn{max-width:240px}
  #pLabel{display:block;overflow:hidden;text-overflow:ellipsis;max-width:220px}
  .chip .plist{background:#141518!important;opacity:1;min-width:300px;left:-10px!important;right:auto!important;box-shadow:0 18px 40px rgba(0,0,0,.85)!important}
  .chip .plist{display:none!important;flex-direction:column;height:auto;padding:4px;border:1px solid #000;max-height:420px;overflow-y:auto}
  .chip .plist.open{display:block!important}
  .chip .plist div{display:block;height:auto;border:0;padding:6px 10px;font-weight:600;letter-spacing:.02em}
  .plist{position:absolute;top:30px;left:0;right:0;background:#151619;border:1px solid #000;border-radius:3px;padding:4px;display:none;z-index:50;box-shadow:0 14px 30px rgba(0,0,0,.7)}
  .plist.open{display:block}
  .plist div{padding:6px 10px;font-size:11px;color:var(--ink2);border-radius:2px;cursor:pointer;white-space:nowrap}
  .plist div:hover,.plist div.on{background:#2b2e33;color:#f4d59a}
  .plist .grp{font-size:8.5px;letter-spacing:.2em;color:#6f747b;padding:7px 10px 3px;cursor:default}
  .plist .grp:hover{background:none;color:#6f747b}
  .chip .pn{min-width:220px}
  .lampbtn{display:flex;align-items:center;gap:5px;cursor:pointer;font-size:8.5px;font-weight:800;letter-spacing:.14em;color:var(--print)}
  .lampbtn::before{content:"";width:15px;height:16px;background:url(console/lamp-off.png) center/contain no-repeat;filter:drop-shadow(0 1px 1px rgba(0,0,0,.6))}
  .lampbtn.on::before{background-image:url(console/lamp-on.png)}
  .lampbtn.on{color:#f4d59a}
"""

def knob(param, colour, size, lo, hi, fmt, marks, label, log=False, step=None):
    a = f'data-p="{param}" data-c="{colour}" data-min="{lo}" data-max="{hi}" data-f="{fmt}" data-marks="{marks}"'
    if log: a += ' data-log="1"'
    if step: a += f' data-step="{step}"'
    return f'<div class="k {size}" {a}><span class="lab">{label}</span></div>'

def rocker(param, label, extra=""):
    return f'<div class="pb rock{extra}" data-p="{param}"><i></i><span>{label}</span></div>'

def lamp(param, extra=""):
    return f'<span class="pb lamp{extra}" data-p="{param}"><i></i></span>'

def choices(param, labels):
    return f'<div class="seg" data-p="{param}">' + "".join(f'<span data-v="{i}">{l}</span>' for i, l in enumerate(labels)) + "</div>"

def band(name, colour_print, cap, gp, fp, qp, glo, ghi, gm, flo, fhi, fm, qlo, qhi, qm, mode=None):
    out = f'<div class="eqband"><span class="bn" style="--bc:{colour_print}">{name}</span>'
    out += knob(gp, cap, "md", glo, ghi, "db", gm, "GAIN")
    out += knob(fp, cap if cap not in ("purple",) else "grey", "sm", flo, fhi, "hz", fm, "FREQ", log=True)
    out += knob(qp, "grey" if name in ("AIR", "HF", "LF") else cap, "sm", qlo, qhi, "q", qm, "Q", log=True)
    out += rocker(mode, "BELL") if mode else '<div class="pb rock" style="visibility:hidden"><i></i><span>BELL</span></div>'
    return out + "</div>"

block_css = """
  .body{display:grid;grid-template-columns:150px 470px 262px 222px;gap:0;padding:10px 8px 12px}
  .col{position:relative;padding:0 10px;display:flex;flex-direction:column;gap:10px}
  .col+.col::before{content:"";position:absolute;left:0;top:4px;bottom:4px;width:2px;background:linear-gradient(90deg,#2a2d31,#5d6168)}
  .blk{display:flex;flex-direction:column}
  .blk+.blk{border-top:1px solid rgba(255,255,255,.12);padding-top:8px}
  .vlist{display:flex;flex-direction:column;gap:7px;padding:2px 4px}
  .vlist button{all:unset;display:flex;align-items:center;gap:6px;cursor:pointer;font-size:9px;font-weight:800;letter-spacing:.14em;color:var(--print)}
  .vlist button::before{content:"";width:16px;height:17px;background:url(console/lamp-off.png) center/contain no-repeat;filter:drop-shadow(0 1px 1px rgba(0,0,0,.6))}
  .vlist button.on::before{background-image:url(console/lamp-on.png)}
  .vlist button.on{color:#f4d59a;text-shadow:0 0 6px rgba(255,170,60,.45);background:none!important;box-shadow:none!important}
  .row2{display:flex;justify-content:space-around;align-items:flex-start}
  .inrow{margin-top:10px}
  .ledm.slim{padding:3px}
  .ledm.slim b{width:8px;height:6px}
  .eqrow{display:grid;grid-template-columns:54px 1fr 1fr 1fr 62px;align-items:center;justify-items:center;padding:2px 0 4px;border-bottom:1px solid rgba(255,255,255,.07)}
  .eqrow:last-child{border-bottom:0}
  .eqrow .bn{justify-self:start;font-size:11px;font-weight:900;letter-spacing:.22em;color:var(--bc);border-left:3px solid var(--bc);padding-left:7px;text-shadow:0 1px 0 rgba(0,0,0,.5)}
  .eqrow .k .lab{margin-top:6px;font-size:8px}
  .filt{display:grid;grid-template-columns:1fr auto 1fr auto;align-items:center;justify-items:center;gap:4px}
  .seg.v{flex-direction:column;gap:5px}
  .k .lab{margin-top:7px}
  .k{margin-bottom:4px}
  .vu{margin:0 auto;width:168px!important;height:101px!important}
"""
extra_css += block_css

def eqrow(name, col, cap, gp, fp, qp, glo, ghi, gm, flo, fhi, fm, qlo, qhi, qm, mode=None, qcap="grey"):
    return (f'<div class="eqrow"><span class="bn" style="--bc:{col}">{name}</span>'
            + knob(gp, cap, "md", glo, ghi, "db", gm, "GAIN")
            + knob(fp, cap, "sm", flo, fhi, "hz", fm, "FREQ", log=True)
            + knob(qp, qcap, "sm", qlo, qhi, "q", qm, "Q", log=True)
            + (rocker(mode, "BELL") if mode else '<div class="pb rock" style="visibility:hidden"><i></i><span>BELL</span></div>') + '</div>')

body = f"""
<div id="stage"><div class="plugin" id="plugin">
  <div class="bar">
    <div class="logo"><b>NOVA CONSOLE</b></div>
    <div class="chip"><button id="pPrev">&lsaquo;</button><div class="pn" id="pName"><span id="pLabel">Default</span><div class="plist" id="pList"></div></div><button id="pNext">&rsaquo;</button></div>
    <div class="chip ab" id="ab"><button data-ab="A" class="on">A</button><button data-ab="B">B</button><button data-ab="copy" title="Copy A to B">A&rarr;B</button></div>
    <div class="spacer"></div>
    <span class="barlab">QUALITY</span>
    {choices("quality", ["ECO", "MIX", "MASTER"])}
    <span class="barlab">OS</span>
    {choices("oversampling", ["OFF", "2&times;", "4&times;"])}
    <div class="lampbtn" data-p="focus_mode" title="Focus: tightens the low end and brings the centre forward">FOCUS</div>
  </div>

  <div class="body">
    <div class="col">
      <div class="blk"><div class="title">CONSOLE</div>
        <div class="modes vlist" data-p="console_mode"><button data-v="0">CLEAN</button><button data-v="1">BRITISH</button><button data-v="2">TUBE / TAPE</button><button data-v="3">GOLD</button><button data-v="4">MODERN</button></div>
      </div>
      <div class="blk"><div class="title">INPUT</div>
        <div class="row2 inrow" style="align-items:center;justify-content:space-between;padding:0 2px 0 14px">{knob("input", "grey", "md", -18, 18, "db", "-18,0,18", "INPUT")}
          <div style="display:flex;gap:2px"><div class="ledm slim" data-n="9" id="inL"></div><div class="ledm slim" data-n="9" id="inR"></div></div></div>
      </div>
      <div class="blk"><div class="title">{lamp("preamp_on", " red")}PRE</div>
        <div class="row2">{knob("drive", "red", "sm", 0, 100, "pct", "0,10", "DRIVE")}{knob("color", "orange", "sm", 0, 100, "pct", "0,10", "COLOR")}</div>
        <div class="row2">{knob("trim", "grey", "sm", -12, 12, "db", "-12,12", "TRIM")}</div>
      </div>
    </div>

    <div class="col">
      <div class="blk"><div class="title">{lamp("filter_on")}FILTERS</div>
        <div class="filt">
          {knob("hpf", "white", "md", 20, 1200, "hz", "20,1.2k", "HPF", log=True)}
          <div class="seg v" data-p="hpf_slope"><span data-v="0">12</span><span data-v="1">24</span><span data-v="2">48</span></div>
          {knob("lpf", "white", "md", 1800, 20000, "hz", "1.8k,20k", "LPF", log=True)}
          <div class="seg v" data-p="lpf_slope"><span data-v="0">12</span><span data-v="1">24</span><span data-v="2">48</span></div>
        </div>
      </div>
      <div class="blk"><div class="title">{lamp("eq_on")}EQUALISER</div>
        {eqrow("AIR", "#9a86b4", "purple", "eq_air", "eq_air_freq", "eq_air_q", -8, 8, "-8,0,+8", 8000, 18000, "8k,18k", 0.4, 1.4, ".4,1.4", "eq_air_mode")}
        {eqrow("HF", "#c4645a", "red", "eq_high", "eq_high_freq", "eq_high_q", -12, 12, "-12,0,+12", 3500, 12000, "3.5k,12k", 0.4, 1.4, ".4,1.4", "eq_high_mode")}
        {eqrow("HMF", "#6f9e76", "green", "eq_high_mid", "eq_high_mid_freq", "eq_high_mid_q", -12, 12, "-12,0,+12", 1000, 7000, "1k,7k", 0.35, 2.5, ".35,2.5", None, "green")}
        {eqrow("LMF", "#7891bf", "blue", "eq_low_mid", "eq_low_mid_freq", "eq_low_mid_q", -12, 12, "-12,0,+12", 180, 1200, "180,1.2k", 0.35, 2.5, ".35,2.5", None, "blue")}
        {eqrow("LF", "#d8d4c8", "black", "eq_low", "eq_low_freq", "eq_low_q", -12, 12, "-12,0,+12", 35, 180, "35,180", 0.4, 1.4, ".4,1.4", "eq_low_mode")}
      </div>
    </div>

    <div class="col">
      <div class="blk"><div class="title">{lamp("comp_on")}COMPRESSOR</div>
        <div style="display:flex;gap:6px">
          <div class="grid" style="grid-template-columns:1fr 1fr;flex:1">
            {knob("comp_ratio", "black", "md", 1, 10, "ratio", "1,2,4,10", "RATIO", log=True)}
            {knob("comp_threshold", "black", "md", -40, 0, "db", "-40,-20,0", "THRESH")}
            {knob("comp_attack", "black", "sm", 0.5, 60, "ms", ".5,60", "ATTACK", log=True)}
            {knob("comp_release", "black", "sm", 20, 500, "ms", "20,500", "RELEASE", log=True)}
            {knob("comp_makeup", "grey", "sm", 0, 24, "db", "0,24", "MAKE-UP")}
            {knob("comp_mix", "grey", "sm", 0, 100, "pct", "0,100", "MIX")}
          </div>
          <div style="display:flex;flex-direction:column;align-items:center">
            <div style="display:flex;gap:3px"><div class="mscale"><span>20</span><span>14</span><span>10</span><span>7</span><span>5</span><span>3</span><span>2</span><span>1</span></div><div class="ledm" id="gr" data-n="8" data-gr="1"></div></div>
            <div class="mlab">GR</div>
          </div>
        </div>
        <div class="row2" style="align-items:center;margin-top:2px">{knob("comp_punch", "orange", "sm", 0, 100, "pct", "0,100", "PUNCH")}
          <div style="display:flex;flex-direction:column;align-items:center;gap:5px"><span class="barlab">SIDECHAIN</span>{choices("sidechain_mode", ["OFF", "INT", "EXT"])}</div></div>
      </div>
      <div class="blk"><div class="title">{lamp("gate_on", " grn")}GATE / EXP</div>
        <div class="grid" style="grid-template-columns:1fr 1fr 1fr">
          {knob("gate_range", "green", "sm", -36, -3, "db", "-36,-3", "RANGE")}
          {knob("gate_threshold", "green", "sm", -70, -10, "db", "-70,-10", "THRESH")}
          {knob("gate_hold", "green", "sm", 0, 500, "ms", "0,500", "HOLD")}
          {knob("gate_attack", "green", "sm", 0.1, 100, "ms", ".1,100", "ATTACK", log=True)}
          {knob("gate_release", "green", "sm", 20, 500, "ms", "20,500", "RELEASE", log=True)}
          <div style="display:flex;align-items:center;height:100%">{rocker("gate_smooth", "SMOOTH")}</div>
        </div>
      </div>
    </div>

    <div class="col">
      <div class="blk"><div class="title">OUTPUT</div>
        <div class="vu"><img class="vf" src="console/vu-face.png"><svg viewBox="0 0 180 96" id="vu"></svg><img class="vg" src="console/vu-glass.png"><img class="vl" src="console/vu-glow.png"><img class="vh" src="console/vu-housing.png"></div>
        <div class="row2" style="align-items:center;margin-top:22px">{knob("output", "grey", "md", -18, 18, "db", "-18,0,18", "OUTPUT")}
          <div style="display:flex;gap:3px"><div class="ledm" data-n="8" id="oL"></div><div class="ledm" data-n="8" id="oR"></div></div></div>
        <div class="row2" style="align-items:center;margin-top:8px;padding-top:14px;border-top:1px solid rgba(255,255,255,.08)">{rocker("smart_gain", "SMART GAIN")}{knob("mix_assist", "grey", "sm", 0, 100, "pct", "0,100", "ASSIST")}</div>
      </div>
      <div class="blk"><div class="title">{lamp("analog_on")}ANALOG</div>
        <div class="grid" style="grid-template-columns:1fr 1fr 1fr">
          {knob("analog_heat", "orange", "sm", 0, 100, "pct", "0,100", "HEAT")}
          {knob("analog_depth", "brown", "sm", 0, 100, "pct", "0,100", "DEPTH")}
          {knob("analog_width", "grey", "sm", 0, 100, "pct", "0,100", "WIDTH")}
          {knob("analog_drift", "grey", "sm", 0, 100, "pct", "0,100", "DRIFT")}
          {knob("analog_crosstalk", "grey", "sm", 0, 100, "pct", "0,100", "X-TALK")}
          {knob("analog_noise", "grey", "sm", 0, 100, "pct", "0,100", "NOISE")}
        </div>
      </div>
    </div>
  </div>
  <div class="foot"><span>NOVA AUDIO</span><span>by International Nova</span><span>CLASS A &middot; BRITISH CONSOLE</span></div>
</div></div>
"""

js = (pathlib.Path(__file__).parent / "console_ui.js").read_text()

html = f"""<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<title>Nova Console</title>
<style>{css}{extra_css}</style>
</head>
<body>
{body}
<script>
{js}
</script>
</body>
</html>
"""
out = root / "Nova Console/Source/ui/public/index.html"
out.write_text(html)
print("wrote", out, len(html))
