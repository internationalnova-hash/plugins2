"""Renders photoreal console knob images and a faceplate texture for the Nova Console mockup.

Each knob is shaded from a height map (knurled skirt + domed plastic cap) with a key light,
fill light, Blinn specular, plastic grain and a soft contact shadow, rendered at 4x and
downsampled. The knob is drawn WITHOUT its pointer: it is rotationally symmetric, so the
lighting stays put while the UI rotates a separate pointer line on top (like the real thing).

python3 render_knobs.py  -> knob-<colour>.png (240 px, transparent) + faceplate.jpg (512 px tile)
"""
import numpy as np
from PIL import Image, ImageFilter
import os

OUT = os.path.dirname(os.path.abspath(__file__))
S = 240           # output size
SS = 4            # supersampling
N = S * SS

COLOURS = {
    "red":    (0.74, 0.12, 0.10),
    "green":  (0.16, 0.48, 0.24),
    "blue":   (0.15, 0.32, 0.64),
    "black":  (0.11, 0.11, 0.12),
    "grey":   (0.62, 0.64, 0.66),
    "cream":  (0.88, 0.85, 0.76),
    "orange": (0.84, 0.44, 0.14),
    "purple": (0.44, 0.28, 0.60),
    "brown":  (0.42, 0.28, 0.18),
}

def smooth(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0, 1)
    return t * t * (3 - 2 * t)

def render(colour, rng):
    y, x = np.mgrid[0:N, 0:N].astype(np.float64)
    c = (N - 1) / 2
    # knob occupies radius 0.80 of the half-size; leaves room for the shadow
    u = (x - c) / (c * 0.80)
    v = (y - c) / (c * 0.80)
    r = np.hypot(u, v)
    th = np.arctan2(v, u)

    R_SK, R_CAP = 1.0, 0.64
    # ── height map ──
    h = np.zeros_like(r)
    # skirt: a cone falling outward, rounded at the outer edge, knurled near the rim
    skirt = 0.42 - 0.12 * (r - R_CAP) / (R_SK - R_CAP)
    edge = 1 - smooth(0.90, 1.0, r)          # round-off at the outer edge
    skirt = skirt * (0.55 + 0.45 * edge)
    knurl = 0.012 * (0.5 + 0.5 * np.cos(th * 96)) * smooth(0.74, 0.80, r) * (1 - smooth(0.97, 1.0, r))
    h = np.where(r <= R_SK, skirt + knurl, 0.0)
    # a small step/groove where the cap sits in the skirt
    groove = -0.035 * np.exp(-((r - R_CAP - 0.02) / 0.012) ** 2)
    h += groove * (r <= R_SK)
    # cap: raised, gently domed, with a fine bevel at its edge
    dome = 0.62 + 0.07 * (1 - (r / R_CAP) ** 2)
    bevel = smooth(R_CAP, R_CAP - 0.035, r)
    h = np.where(r <= R_CAP, h * (1 - bevel) + dome * bevel, h)

    # ── normals ──
    px = 1.0 / (c * 0.80)
    gy, gx = np.gradient(h, px)
    nx, ny, nz = -gx, -gy, np.ones_like(h)
    n = np.sqrt(nx * nx + ny * ny + nz * nz)
    nx, ny, nz = nx / n, ny / n, nz / n

    # ── materials ──
    cap = r <= R_CAP - 0.004
    inside = r <= R_SK
    base = np.empty(h.shape + (3,))
    sk = np.array([0.075, 0.078, 0.085]) ** 1.6        # satin dark grey skirt
    base[...] = sk
    base[cap] = np.array(colour) ** 2.2     # sRGB -> linear
    # plastic grain + faint radial machining on the skirt
    grain = rng.normal(0, 1, h.shape)
    grain = np.array(Image.fromarray(((grain * 0.5 + 0.5).clip(0, 1) * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(1.2))) / 255.0 - 0.5
    base *= (1 + 0.10 * grain)[..., None]
    base[~cap] *= (1 + 0.05 * np.cos(r[~cap] * 220))[..., None]

    # ── lighting (studio: key from top-left, soft fill, top-down overhead) ──
    def L(vec):
        a = np.array(vec, dtype=np.float64); return a / np.linalg.norm(a)
    key, fill, top = L((-0.45, -0.65, 0.62)), L((0.6, 0.3, 0.75)), L((0, 0, 1))
    view = np.array([0, 0, 1.0])
    def lam(l): return np.clip(nx * l[0] + ny * l[1] + nz * l[2], 0, 1)
    def spec(l, p):
        hv = l + view; hv = hv / np.linalg.norm(hv)
        return np.clip(nx * hv[0] + ny * hv[1] + nz * hv[2], 0, 1) ** p
    diffuse = 0.10 + 0.85 * lam(key) + 0.20 * lam(fill) + 0.12 * lam(top)
    shin = np.where(cap, 55.0, 22.0)
    ks = np.where(cap, 0.32, 0.30)
    if tuple(colour) == COLOURS["black"]:
        ks = np.where(cap, 0.55, ks)
    specular = ks * (spec(key, shin) + 0.35 * spec(fill, shin * 0.7)) + np.where(cap, 0.05, 0.03) * spec(top, 6)
    # soft area-light sheen across the cap (what makes plastic read as plastic)
    sheen = np.where(cap, 0.06 * np.exp(-(((u + 0.18) / 0.32) ** 2 + ((v + 0.26) / 0.16) ** 2)), 0)
    # ambient occlusion: darker in the groove and toward the outer edge's underside
    ao = 1 - 0.55 * np.exp(-((r - R_CAP - 0.02) / 0.03) ** 2) - 0.25 * smooth(0.93, 1.0, r)

    col = base * (diffuse * ao)[..., None] + (specular + sheen)[..., None]
    col = np.clip(col, 0, 1) ** (1 / 2.2)       # to sRGB

    # ── alpha + contact shadow ──
    alpha = smooth(R_SK + 0.006, R_SK - 0.006, r)
    sh_r = np.hypot(u, v - 0.10)
    shadow = (1 - smooth(0.86, 1.22, sh_r)) * 0.75
    out_a = alpha + shadow * (1 - alpha)
    out_rgb = (col * alpha[..., None]) / np.maximum(out_a, 1e-6)[..., None]
    img = np.dstack([out_rgb, out_a])
    im = Image.fromarray((img * 255).clip(0, 255).astype(np.uint8), "RGBA").resize((S, S), Image.LANCZOS)
    return im

def faceplate(rng, size=512):
    # painted steel: mid grey with fine powder-coat speckle and faint vertical brushing (tileable)
    base = np.array([0.30, 0.315, 0.335])
    speck = rng.normal(0, 1, (size, size))
    speck = np.array(Image.fromarray(((speck * 0.5 + 0.5).clip(0, 1) * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(0.6))) / 255.0 - 0.5
    brush = rng.normal(0, 1, (1, size)).repeat(size, 0)
    brush = np.array(Image.fromarray(((brush * 0.5 + 0.5).clip(0, 1) * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur((0.4, 0)))) / 255.0 - 0.5
    blot = rng.normal(0, 1, (size // 32, size // 32))
    blot = np.array(Image.fromarray(((blot * 0.5 + 0.5).clip(0, 1) * 255).astype(np.uint8)).resize((size, size), Image.BICUBIC)) / 255.0 - 0.5
    v = 1 + 0.07 * speck + 0.025 * brush + 0.03 * blot
    img = np.clip((base ** 2.2)[None, None, :] * v[..., None], 0, 1) ** (1 / 2.2)
    return Image.fromarray((img * 255).astype(np.uint8), "RGB")

if __name__ == "__main__":
    rng = np.random.default_rng(7)
    for name, col in COLOURS.items():
        render(col, rng).save(os.path.join(OUT, f"knob-{name}.png"), optimize=True)
        print("knob", name)
    faceplate(rng).save(os.path.join(OUT, "faceplate.jpg"), quality=90)
    print("faceplate")
