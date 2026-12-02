"""Recolours Nova 7even's photographic desk knob (static rim + rotating cap, red) into the
Nova Console cap colours. Only the red plastic changes; the tan/metal parts, the white pointer
and all the baked-in light and shadow stay exactly as photographed.

python3 recolor_7even.py  -> rim-<colour>.png + cap-<colour>.png
"""
import os
import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "..", "..", "Nova 7even", "Source", "ui", "public", "img")

# target: (hue 0-1, saturation multiplier, value multiplier, saturation floor/override)
TARGETS = {
    # muted, aged satin plastic - deep and slightly greyed, like worn console caps
    "red":    (0.990, 0.68, 0.74, None),
    "green":  (0.385, 0.45, 0.60, None),
    "blue":   (0.600, 0.48, 0.70, None),
    "orange": (0.070, 0.55, 0.80, None),
    "purple": (0.760, 0.32, 0.64, None),
    "brown":  (0.070, 0.40, 0.55, None),
    "black":  (0.600, 0.00, 0.26, 0.05),
    "grey":   (0.580, 0.00, 0.80, 0.04),
    "cream":  (0.115, 0.00, 1.30, 0.13),
}

def rgb_to_hsv(a):
    r, g, b = a[..., 0], a[..., 1], a[..., 2]
    mx, mn = a.max(-1), a.min(-1)
    d = mx - mn
    h = np.zeros_like(mx)
    m = d > 1e-6
    rr = m & (mx == r); gg = m & (mx == g) & ~rr; bb = m & ~rr & ~gg
    h[rr] = ((g - b)[rr] / d[rr]) % 6
    h[gg] = (b - r)[gg] / d[gg] + 2
    h[bb] = (r - g)[bb] / d[bb] + 4
    h = h / 6
    s = np.where(mx > 1e-6, d / np.maximum(mx, 1e-6), 0)
    return h, s, mx

def hsv_to_rgb(h, s, v):
    i = np.floor(h * 6).astype(int) % 6
    f = h * 6 - np.floor(h * 6)
    p, q, t = v * (1 - s), v * (1 - f * s), v * (1 - (1 - f) * s)
    out = np.zeros(h.shape + (3,))
    for k, (R, G, B) in enumerate([(v, t, p), (q, v, p), (p, v, t), (p, q, v), (t, p, v), (v, p, q)]):
        m = i == k
        out[m] = np.stack([R[m], G[m], B[m]], -1)
    return out

def recolor(path, target):
    im = np.asarray(Image.open(path).convert("RGBA")).astype(np.float64) / 255
    rgb, a = im[..., :3], im[..., 3]
    h, s, v = rgb_to_hsv(rgb)
    # the red plastic: red hue, saturated enough (leaves tan metal, white pointer, black alone)
    hd = np.minimum(np.abs(h - 0.0), np.abs(h - 1.0))
    w = np.clip((0.09 - hd) / 0.04, 0, 1) * np.clip((s - 0.28) / 0.15, 0, 1)
    th, sm, vm, sfix = target
    s2 = np.full_like(s, sfix) if sfix is not None else np.clip(s * sm, 0, 1)
    v2 = np.clip(v * vm, 0, 1)
    new = hsv_to_rgb(np.full_like(h, th), s2, v2)
    out = rgb * (1 - w[..., None]) + new * w[..., None]
    return Image.fromarray((np.dstack([out, a]) * 255).clip(0, 255).astype(np.uint8))

if __name__ == "__main__":
    for name, t in TARGETS.items():
        recolor(os.path.join(SRC, "desk-knob-rim-red.png"), t).save(os.path.join(HERE, f"rim-{name}.png"))
        recolor(os.path.join(SRC, "desk-knob-red.png"), t).save(os.path.join(HERE, f"cap-{name}.png"))
        print(name)
