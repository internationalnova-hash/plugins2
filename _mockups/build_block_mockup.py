#!/usr/bin/env python3
"""Compact SSL-style block layout mockup for Nova Console, reusing the approved strip
mockup's look (photo knobs, lamps, rockers, VU) - only the layout changes."""
import pathlib
root = pathlib.Path.home() / "Nova/plugins2/_mockups"
src = (root / "nova-console-strip.html").read_text()
css = src[src.index("<style>") + 7: src.index("</style>")]
script = src[src.rindex("<script>") + 8: src.rindex("</script>")]

css += """
  .plugin{width:1120px}
  .body{display:grid;grid-template-columns:150px 470px 262px 222px;gap:0;padding:10px 8px 12px}
  .col{position:relative;padding:0 10px;display:flex;flex-direction:column;gap:10px}
  .col+.col::before{content:"";position:absolute;left:0;top:4px;bottom:4px;width:2px;background:linear-gradient(90deg,#2a2d31,#5d6168)}
  .blk{display:flex;flex-direction:column}
  .blk+.blk{border-top:1px solid rgba(255,255,255,.12);padding-top:8px}
  .vlist{display:flex;flex-direction:column;gap:7px;padding:2px 4px}
  .vlist button{all:unset;display:flex;align-items:center;gap:6px;cursor:pointer;font-size:9px;font-weight:800;letter-spacing:.14em;color:var(--print)}
  .vlist button::before{content:"";width:16px;height:17px;background:url(console-assets/lamp-off.png) center/contain no-repeat;filter:drop-shadow(0 1px 1px rgba(0,0,0,.6))}
  .vlist button.on::before{background-image:url(console-assets/lamp-on.png)}
  .vlist button.on{color:#f4d59a;text-shadow:0 0 6px rgba(255,170,60,.45)}
  .row2{display:flex;justify-content:space-around;align-items:flex-start}
  /* EQ: one row per band, like a console channel's EQ section */
  .eqrow{display:grid;grid-template-columns:54px 1fr 1fr 1fr 62px;align-items:center;justify-items:center;padding:2px 0 4px;border-bottom:1px solid rgba(255,255,255,.07)}
  .eqrow:last-child{border-bottom:0}
  .eqrow .bn{justify-self:start;font-size:11px;font-weight:900;letter-spacing:.22em;color:var(--bc);border-left:3px solid var(--bc);padding-left:7px;text-shadow:0 1px 0 rgba(0,0,0,.5)}
  .eqrow .k{margin-bottom:2px}
  .eqrow .k .lab{margin-top:6px;font-size:8px}
  .filt{display:grid;grid-template-columns:1fr auto 1fr auto;align-items:center;justify-items:center;gap:4px}
  .seg.v{flex-direction:column;gap:5px}
  .k .lab{margin-top:7px}
  .k{margin-bottom:4px}
  .vu{margin:0 auto;width:176px!important;height:106px!important}
"""
css = css.replace(".plugin{width:1580px;", ".plugin{")

K = lambda c, lo, hi, v, f, marks, lab, size="sm", log=False: (
    f'<div class="k {size}" data-c="{c}" data-min="{lo}" data-max="{hi}" data-v="{v}" data-f="{f}" data-marks="{marks}"' + (' data-log="1"' if log else '') + f'><span class="lab">{lab}</span></div>')
LAMP = lambda extra="", on=True: f'<span class="pb pbc{extra}{" on" if on else ""}"><i>IN</i></span>'
ROCK = lambda lab, on=False, hidden=False: f'<div class="pb pbc{" on" if on else ""}"' + (' style="visibility:hidden"' if hidden else '') + f'><i>{lab}</i></div>'

def eqrow(name, col, cap, glo, ghi, gm, flo, fhi, fv, fm, qlo, qhi, qv, qm, bell=True, qcap="grey"):
    return (f'<div class="eqrow"><span class="bn" style="--bc:{col}">{name}</span>'
            + K(cap, glo, ghi, 0, "db", gm, "GAIN", "md")
            + K(cap, flo, fhi, fv, "hz", fm, "FREQ", "sm", True)
            + K(qcap if qcap else cap, qlo, qhi, qv, "q", qm, "Q", "sm", True)
            + (ROCK("BELL") if bell else ROCK("BELL", hidden=True)) + '</div>')

body = f"""
<div class="plugin" id="plugin">
  <div class="bar">
    <div class="logo"><b>NOVA CONSOLE</b></div>
    <div class="chip"><button>&lsaquo;</button><div class="pn">Lead Vocal &middot; British Polish</div><button>&rsaquo;</button></div>
    <div class="chip ab"><button class="on">A</button><button>B</button><button>A&rarr;B</button></div>
    <div class="spacer"></div>
    <span class="barlab">QUALITY</span>
    <div class="seg"><span>ECO</span><span class="on">MIX</span><span>MASTER</span></div>
    <span class="barlab">OS</span>
    <div class="seg"><span>OFF</span><span class="on">2&times;</span><span>4&times;</span></div>
  </div>

  <div class="body">
    <!-- LEFT: console type, input, preamp -->
    <div class="col">
      <div class="blk"><div class="title">CONSOLE</div>
        <div class="vlist" id="modes2"><button>CLEAN</button><button class="on">BRITISH</button><button>TUBE / TAPE</button><button>GOLD</button><button>MODERN</button></div>
      </div>
      <div class="blk"><div class="title">INPUT</div>
        <div class="row2" style="align-items:center">{K("grey", -18, 18, 0, "db", "-18,0,18", "INPUT", "md")}
          <div style="display:flex;gap:3px"><div class="ledm" data-n="10" id="inL"></div><div class="ledm" data-n="10" id="inR"></div></div></div>
      </div>
      <div class="blk"><div class="title">{LAMP(" red")}PRE</div>
        <div class="row2">{K("red", 0, 100, 38, "pct", "0,10", "DRIVE")}{K("orange", 0, 100, 50, "pct", "0,10", "COLOR")}</div>
        <div class="row2">{K("grey", -12, 12, 0, "db", "-12,12", "TRIM")}</div>
      </div>
    </div>

    <!-- CENTRE: filters + EQ bands as rows -->
    <div class="col">
      <div class="blk"><div class="title">{LAMP()}FILTERS</div>
        <div class="filt">
          {K("white", 20, 1200, 80, "hz", "20,1.2k", "HPF", "md", True)}
          <div class="seg v"><span>12</span><span class="on">24</span><span>48</span></div>
          {K("white", 1800, 20000, 20000, "hz", "1.8k,20k", "LPF", "md", True)}
          <div class="seg v"><span>12</span><span class="on">24</span><span>48</span></div>
        </div>
      </div>
      <div class="blk"><div class="title">{LAMP()}EQUALISER</div>
        {eqrow("AIR", "#9a86b4", "purple", -8, 8, "-8,0,+8", 8000, 18000, 14500, "8k,18k", 0.4, 1.4, 0.75, ".4,1.4")}
        {eqrow("HF", "#c4645a", "red", -12, 12, "-12,0,+12", 3500, 12000, 7600, "3.5k,12k", 0.4, 1.4, 0.7, ".4,1.4")}
        {eqrow("HMF", "#6f9e76", "green", -12, 12, "-12,0,+12", 1000, 7000, 2800, "1k,7k", 0.35, 2.5, 0.85, ".35,2.5", bell=False, qcap="green")}
        {eqrow("LMF", "#7891bf", "blue", -12, 12, "-12,0,+12", 180, 1200, 420, "180,1.2k", 0.35, 2.5, 0.8, ".35,2.5", bell=False, qcap="blue")}
        {eqrow("LF", "#d8d4c8", "black", -12, 12, "-12,0,+12", 35, 180, 90, "35,180", 0.4, 1.4, 0.62, ".4,1.4")}
      </div>
    </div>

    <!-- RIGHT: dynamics -->
    <div class="col">
      <div class="blk"><div class="title">{LAMP()}COMPRESSOR</div>
        <div style="display:flex;gap:6px">
          <div class="grid" style="grid-template-columns:1fr 1fr;flex:1">
            {K("black", 1, 10, 4, "ratio", "1,2,4,10", "RATIO", "md", True)}
            {K("black", -40, 0, -16, "db", "-40,-20,0", "THRESH", "md")}
            {K("black", 0.5, 60, 15, "ms", ".5,60", "ATTACK", "sm", True)}
            {K("black", 20, 500, 180, "ms", "20,500", "RELEASE", "sm", True)}
            {K("grey", 0, 24, 3, "db", "0,24", "MAKE-UP")}
            {K("grey", 0, 100, 100, "pct", "0,100", "MIX")}
          </div>
          <div style="display:flex;flex-direction:column;align-items:center">
            <div style="display:flex;gap:3px"><div class="mscale"><span>20</span><span>14</span><span>10</span><span>7</span><span>5</span><span>3</span><span>2</span><span>1</span></div><div class="ledm" id="gr" data-n="8" data-gr="1"></div></div>
            <div class="mlab">GR</div>
          </div>
        </div>
        <div class="row2" style="align-items:center;margin-top:2px">{K("orange", 0, 100, 35, "pct", "0,100", "PUNCH")}
          <div style="display:flex;flex-direction:column;align-items:center;gap:5px"><span class="barlab">SIDECHAIN</span><div class="seg"><span class="on">OFF</span><span>INT</span><span>EXT</span></div></div></div>
      </div>
      <div class="blk"><div class="title"><span class="pb pbc grn"><i>IN</i></span>GATE / EXP</div>
        <div class="grid" style="grid-template-columns:1fr 1fr 1fr">
          {K("green", -36, -3, -18, "db", "-36,-3", "RANGE")}
          {K("green", -70, -10, -42, "db", "-70,-10", "THRESH")}
          {K("green", 0, 500, 40, "ms", "0,500", "HOLD")}
          {K("green", 0.1, 100, 8, "ms", ".1,100", "ATTACK", "sm", True)}
          {K("green", 20, 500, 120, "ms", "20,500", "RELEASE", "sm", True)}
          <div style="display:flex;align-items:center;height:100%">{ROCK("SMOOTH", True)}</div>
        </div>
      </div>
    </div>

    <!-- FAR RIGHT: analog + output -->
    <div class="col">
      <div class="blk"><div class="title">OUTPUT</div>
        <div class="vu"><img class="vf" src="console-assets/vu-face.png"><svg viewBox="0 0 180 96" id="vu"></svg><img class="vg" src="console-assets/vu-glass.png"><img class="vl" src="console-assets/vu-glow.png"><img class="vh" src="console-assets/vu-housing.png"></div>
        <div class="row2" style="align-items:center;margin-top:6px">{K("grey", -18, 18, 0, "db", "-18,0,18", "OUTPUT", "md")}
          <div style="display:flex;gap:3px"><div class="ledm" data-n="10" id="oL"></div><div class="ledm" data-n="10" id="oR"></div></div></div>
        <div class="row2" style="align-items:center">{ROCK("SMART GAIN")}{K("grey", 0, 100, 50, "pct", "0,100", "ASSIST")}</div>
      </div>
      <div class="blk"><div class="title">{LAMP()}ANALOG</div>
        <div class="grid" style="grid-template-columns:1fr 1fr 1fr">
          {K("orange", 0, 100, 28, "pct", "0,100", "HEAT")}
          {K("brown", 0, 100, 24, "pct", "0,100", "DEPTH")}
          {K("grey", 0, 100, 52, "pct", "0,100", "WIDTH")}
          {K("grey", 0, 100, 12, "pct", "0,100", "DRIFT")}
          {K("grey", 0, 100, 0, "pct", "0,100", "X-TALK")}
          {K("grey", 0, 100, 0, "pct", "0,100", "NOISE")}
        </div>
      </div>
    </div>
  </div>
  <div class="foot"><span>NOVA AUDIO</span><span>by International Nova</span><span>CLASS A &middot; BRITISH CONSOLE</span></div>
</div>
"""
script = script.replace('document.querySelectorAll(".modes").forEach', 'document.querySelectorAll(".modes,.vlist").forEach')
html = f"""<!doctype html>
<html lang="en"><head><meta charset="utf-8"><title>Nova Console · block layout mockup</title>
<style>{css}</style></head>
<body><div>
<div class="note">Mockup &middot; <b>Nova Console</b>, compact console-channel layout: input &amp; pre on the left, filters + EQ bands as rows in the centre, dynamics right, VU/output &amp; analog far right.</div>
{body}
</div>
<script>{script}</script>
</body></html>"""
(root / "nova-console-block.html").write_text(html)
print("ok")
