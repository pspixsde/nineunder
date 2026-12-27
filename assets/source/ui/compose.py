"""HUD art: puts fire round the icon layers and paints everything that is not rock.

    python assets/source/ui/compose.py <layer dir> [name ...]      (numpy, Pillow)

Reads what render_icons.py and render_frames.py wrote, writes assets/ui/icons and assets/ui/hud.
ImGui blends straight alpha, so every image keeps its colour under transparent pixels (`bleed`):
otherwise the mip chain draws dark fringes.
"""
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter

ROOT = Path(__file__).resolve().parents[3]
LAYERS = Path(sys.argv[1]).resolve()
ONLY = sys.argv[2:]
ICONS, HUD = ROOT / "assets/ui/icons", ROOT / "assets/ui/hud"


# --- Noise -------------------------------------------------------------------------------------
def value_noise(x, y, seed, px=0, py=0):
    """Smooth lattice noise 0..1; px / py > 0: repeats after that many cells."""
    xi, yi = np.floor(x).astype(np.int64), np.floor(y).astype(np.int64)
    fx, fy = x - xi, y - yi
    fx, fy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
    tab = np.random.default_rng(seed).random((256, 256))

    def at(i, j):
        return tab[(j % py if py else j) & 255, (i % px if px else i) & 255]

    a, b = at(xi, yi), at(xi + 1, yi)
    c, d = at(xi, yi + 1), at(xi + 1, yi + 1)
    return (a + (b - a) * fx) * (1 - fy) + (c + (d - c) * fx) * fy


def fbm(x, y, seed, octaves=4, px=0, py=0):
    out, amp, total = 0.0, 0.5, 0.0
    for o in range(octaves):
        k = 2 ** o
        out = out + amp * value_noise(x * k, y * k, seed + o, px * k, py * k)
        total += amp
        amp *= 0.5
    return out / total


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def grid(w, h):
    """x -1..1 (times the aspect), y -1..1 upwards."""
    y, x = np.mgrid[0:h, 0:w]
    return (x + 0.5) / h * 2 - w / h, 1 - (y + 0.5) / h * 2


# --- Colour ------------------------------------------------------------------------------------
LAVA = [(0.0, (8, 3, 4)), (0.25, (74, 10, 6)), (0.5, (206, 58, 12)), (0.72, (255, 138, 34)), (0.88, (255, 208, 104)), (1.0, (255, 244, 206))]
PURE = [(0.0, (30, 14, 2)), (0.3, (140, 74, 12)), (0.6, (244, 176, 62)), (0.8, (255, 226, 140)), (1.0, (255, 253, 240))]
SOUL = [(0.0, (14, 6, 26)), (0.3, (66, 26, 120)), (0.6, (146, 84, 226)), (0.8, (200, 160, 255)), (1.0, (250, 242, 255))]


def ramp(t, stops):
    t = np.clip(t, 0, 1)
    at = [s[0] for s in stops]
    return np.stack([np.interp(t, at, [s[1][c] / 255 for s in stops]) for c in range(3)], -1)


def over(dst, rgb, a):
    a = np.clip(a, 0, 1)[..., None]
    return dst * (1 - a) + rgb * a


def screen(dst, rgb):
    return 1 - (1 - np.clip(dst, 0, 1)) * (1 - np.clip(rgb, 0, 1))


def blur(a, r):
    im = Image.fromarray((np.clip(a, 0, 1) * 255).astype(np.uint8))
    return np.asarray(im.filter(ImageFilter.GaussianBlur(r)), float) / 255


def layer(name, flip=False, zoom=1.0, shift=(0.0, 0.0)):
    """zoom about the centre, then shift (in half widths, y up)."""
    im = Image.open(LAYERS / f"{name}.png").convert("RGBA")
    if flip:
        im = im.transpose(Image.FLIP_LEFT_RIGHT)
    if zoom != 1.0 or shift != (0.0, 0.0):
        w, h = im.size
        k = 1.0 / zoom
        im = im.transform(im.size, Image.AFFINE, (k, 0, w / 2 * (1 - k) - shift[0] * w / 2 * k, 0, k, h / 2 * (1 - k) + shift[1] * h / 2 * k), Image.BICUBIC)
    a = np.asarray(im, float) / 255
    return a[..., :3], a[..., 3]


def bleed(rgb, a):
    """Spread the edge colour out under the transparent pixels."""
    out, w = rgb * a[..., None], a.copy()
    fill = np.zeros_like(rgb)
    have = np.zeros_like(a)
    for r in (2, 6, 18, 60):
        ww = blur(w, r)
        cc = np.stack([blur(out[..., c], r) for c in range(3)], -1)
        ok = (ww > 0.02) & (have == 0)
        fill[ok] = (cc / np.maximum(ww, 1e-4)[..., None])[ok]
        have[ok] = 1
    k = (a > 0.6)[..., None]
    return np.where(k, rgb, np.where(have[..., None] > 0, fill, rgb.mean((0, 1)) if a.max() == 0 else fill))


def save(path, rgb, a=None, fill=True):
    path.parent.mkdir(parents=True, exist_ok=True)
    if a is None:
        Image.fromarray((np.clip(rgb, 0, 1) * 255 + 0.5).astype(np.uint8)).save(path, optimize=True)
        return
    if fill:
        rgb = bleed(rgb, a)
    out = np.dstack([np.broadcast_to(rgb, a.shape + (3,)), a])
    Image.fromarray((np.clip(out, 0, 1) * 255 + 0.5).astype(np.uint8), "RGBA").save(path, optimize=True)


def white(path, a):
    save(path, np.ones(a.shape + (3,)), a, fill=False)


# --- Icons -------------------------------------------------------------------------------------
def grade(rgb, gain=1.35, gamma=1.18):
    """Deeper blacks, hotter lava: it has to read at 90 pixels."""
    lum = rgb.mean(-1, keepdims=True)
    out = np.clip(np.power(np.clip(lum + (rgb - lum) * 1.18, 0, 1), gamma) * gain, 0, 1)
    fire = smooth(0.18, 0.55, rgb[..., 0] - rgb[..., 2])[..., None]
    return out * (0.52 + 0.48 * fire)  # the rock steps back, the cracks stay


def flames(x, y, seed, scale=3.0, warp=0.5):
    """Upright fire texture 0..1."""
    wx = fbm(x * scale * 0.7 + 9, y * scale * 0.45, seed, 3) - 0.5
    n = fbm((x + wx * warp) * scale, (y - np.abs(wx) * 0.4) * scale * 0.42, seed + 7, 5)
    ridge = 1 - np.abs(n * 2 - 1)
    return np.clip(0.55 * n + 0.55 * ridge ** 2.2, 0, 1)


def person(img, name, flip=False, glow=10, glow_gain=0.55, gain=1.35, zoom=1.0, shift=(0.0, 0.0)):
    rgb, a = layer(name, flip, zoom, shift)
    rgb = grade(rgb, gain)
    # A dark cut-out behind him keeps the silhouette off the fire.
    img = over(img, np.zeros(3), blur(a, 9) * 0.75)
    img = over(img, rgb, a)
    hot = np.clip((rgb[..., 0] - 0.55) * 2.0, 0, 1) * a
    halo = np.stack([blur(rgb[..., c] * hot, glow) for c in range(3)], -1)
    return screen(img, halo * glow_gain * 2)


def icon_wave(x, y):
    r = np.hypot(x, y)
    f = flames(x, y, 3, 2.6)
    img = ramp(0.10 + 0.34 * f * smooth(1.2, -0.6, y), LAVA)
    img = over(img, ramp(0.62 + 0.3 * f, LAVA), smooth(0.75, 0.0, np.hypot(x * 0.8, y + 0.35)) * 0.75)
    img = person(img, "wave")
    # The wave rolls out of his fists towards us, crest first.
    crest = -0.50 + 0.10 * np.cos(x * 2.4) + 0.20 * (fbm(x * 3.2, y * 0.6, 21, 4) - 0.5) + 0.26 * np.exp(-((np.abs(x) - 0.58) / 0.16) ** 2)
    body = smooth(crest + 0.05, crest - 0.05, y)
    melt = 1 - np.abs(fbm(x * 3.4 + 1.5 * fbm(x * 2, y * 3, 31, 3), y * 5.5, 33, 5) * 2 - 1)
    heat = 0.34 + 0.72 * melt ** 3 + 0.5 * np.exp(-((y - crest) / 0.07) ** 2)
    img = over(img, ramp(heat, LAVA), body)
    glow = np.exp(-np.maximum(y - crest, 0) / 0.16) * (1 - body)
    img = screen(img, ramp(0.62 * glow, LAVA) * glow[..., None])
    return img, r


def icon_dash(x, y):
    r = np.hypot(x, y)
    lean = y + 0.16 * x
    streak = fbm(x * 0.55 + 4, lean * 7.0 + 0.5 * np.sin(x * 2), 41, 5)
    tail = smooth(0.9, -0.9, x)
    fire = np.clip((streak - 0.30) * 2.6, 0, 1) * smooth(1.05, 0.1, np.abs(lean))
    img = ramp(0.12 + 0.95 * fire * (0.30 + 0.70 * tail), LAVA)
    img = person(img, "dash", flip=True, zoom=1.14, shift=(0.07, 0.02))
    front = np.clip((fbm(x * 0.8 + 11, lean * 6.0, 47, 4) - 0.55) * 5.5, 0, 1) * smooth(0.10, -0.6, x) * smooth(0.85, 0.2, np.abs(lean))
    return over(img, ramp(0.60 + 0.40 * front, LAVA), front * 0.95), r


def icon_barrier(x, y):
    r = np.hypot(x, y)
    f = flames(x, y, 53, 2.2)
    img = ramp(0.16 + 0.78 * np.exp(-(np.hypot(x * 0.8, y - 0.45) / 0.62) ** 2) * (0.70 + 0.6 * f), LAVA)
    img = person(img, "barrier", shift=(0.0, 0.12))
    # The shield stands before him: only the horns and the eyes look over it.
    rgb, a = layer("barrier_shield", zoom=1.0, shift=(0.0, -0.26))
    hot = smooth(0.25, 0.55, rgb[..., 0] - rgb[..., 2])
    rock = np.clip(rgb * 1.12, 0, 1)
    img = over(img, np.zeros(3), blur(a, 14) * 0.85)
    img = over(img, rock * (1 - hot[..., None]) + ramp(0.58 + 0.40 * rgb.mean(-1), LAVA) * hot[..., None], a)
    glow = blur(hot * a, 9)
    return screen(img, ramp(np.clip(glow * 1.1, 0, 0.7), LAVA) * np.clip(glow * 1.6, 0, 1)[..., None]), r


def icon_ult(x, y):
    r = np.hypot(x, y)
    f = flames(x, y, 61, 2.4, 0.8)
    crown = smooth(1.25, 0.15, np.hypot(x * 0.95, (y - 0.25) * 0.85))
    img = ramp(0.16 + 0.95 * f * crown + 0.22 * crown, LAVA)
    img = person(img, "ult", glow=14, glow_gain=0.7, gain=1.5)
    lick = np.clip((flames(x, y, 71, 3.2, 0.9) - 0.56) * 5, 0, 1) * smooth(-0.25, -0.95, y)
    return over(img, ramp(0.5 + 0.5 * lick, LAVA), lick * 0.85), r


def icons():
    x, y = grid(512, 512)
    for name, fn in (("wave", icon_wave), ("dash", icon_dash), ("barrier", icon_barrier), ("ult", icon_ult)):
        if not (LAYERS / f"{name}.png").exists():
            continue
        img, r = fn(x, y)
        img = img * (1 - 0.72 * smooth(0.66, 1.0, r))[..., None]
        img = np.asarray(Image.fromarray((np.clip(img, 0, 1) * 255).astype(np.uint8)).filter(ImageFilter.UnsharpMask(3, 70, 2)), float) / 255
        save(ICONS / f"{name}.png", img)


# --- Frames ------------------------------------------------------------------------------------
def frames():
    for name in ("ring", "ring_level", "ring_ult", "bar", "slag"):
        rgb, a = layer(f"frames/{name}_rock")
        rgb = np.clip(rgb * 1.45, 0, 1)
        shade = blur(np.pad(a, 0), 5 if name != "bar" else 4) * 0.8  # a soft drop shadow, in the same image
        aa = a + (1 - a) * shade
        save(HUD / f"{name}.png", np.where(a[..., None] > 0.02, rgb * (a / np.maximum(aa, 1e-4))[..., None], 0), aa, fill=False)
        rgb, a = layer(f"frames/{name}_heat")
        lum = rgb.max(-1)
        # Black becomes clear; what glows also glows past its own edge.
        r = 7 if name.startswith("ring") else 5
        halo = blur(lum, r) * 0.75 + blur(lum, r * 2.4) * 0.6
        alpha = np.clip(lum * 1.3 + halo * 0.55, 0, 1)
        core = np.where(lum[..., None] > 0.03, rgb / np.maximum(lum, 1e-3)[..., None], np.array([1.0, 0.36, 0.06]))
        mix = np.clip(lum * 1.6, 0, 1)[..., None]
        edge = 1 if name != "bar" else smooth(0, 0.08, 1 - np.abs(grid(a.shape[1], a.shape[0])[1]))
        save(HUD / f"{name}_heat.png", core * mix + np.array([1.0, 0.36, 0.06]) * (1 - mix), alpha * edge, fill=False)


# --- Fire, light, smoke ------------------------------------------------------------------------
FLAME_FRAMES = 16


def flame_ring(n, frame):
    """Fire standing on a ring (radius 0.60 of the cell, centre 0.10 low), loops over FLAME_FRAMES. -> intensity 0..1"""
    x, y = grid(n, n)
    x, y = x * 1.0, y * 1.0 + 0.10
    t = frame / FLAME_FRAMES
    up = 8 * t  # whole noise periods: it loops
    wx = fbm(x * 2.5 + 20, y * 2.0 - up * 0.5 + 8, 81, 3, 0, 4) - 0.5
    wx = wx * smooth(-0.6, 0.6, y)
    n1 = fbm((x + wx * 0.45) * 7.5 + 40, y * 2.0 - up + 16, 83, 4, 0, 8)
    lick = fbm((x + wx * 0.6) * 15.0 + 90, y * 4.0 - up * 2 + 32, 87, 3, 0, 16)  # finer tongues inside the big ones
    n1 = np.clip(n1 + 0.40 * (lick - 0.5), 0, 1)
    best = np.zeros_like(x)
    # Distance above the ring's rim, measured straight down: flames rise, they do not fan out.
    for k in range(26):
        h = k / 25 * 0.46
        r = np.hypot(x, y - h)
        band = np.exp(-((r - 0.60) / 0.045) ** 2)
        best = np.maximum(best, band * (1 - h / 0.50) ** 1.35 * smooth(0.26 + 0.72 * h, 0.60 + 0.62 * h, n1))
    side = smooth(-0.95, 0.1, y)
    return np.clip(best * (0.35 + 0.65 * side) * 1.5, 0, 1)


def fire():
    cell = 224
    body, core = Image.new("L", (cell * 4, cell * 4)), Image.new("L", (cell * 4, cell * 4))
    for f in range(FLAME_FRAMES):
        i = flame_ring(cell, f)
        at = (f % 4 * cell, f // 4 * cell)
        body.paste(Image.fromarray((np.clip(blur(i, 1.2), 0, 1) ** 1.25 * 255).astype(np.uint8)), at)
        core.paste(Image.fromarray((smooth(0.45, 1.0, i) ** 1.6 * 255).astype(np.uint8)), at)
    white(HUD / "flame_body.png", np.asarray(body, float) / 255)
    white(HUD / "flame_core.png", np.asarray(core, float) / 255)


def lights():
    x, y = grid(256, 256)
    r = np.hypot(x, y)
    white(HUD / "glow.png", np.clip((np.exp(-r * r * 3.6) - np.exp(-3.6)) / (1 - np.exp(-3.6)), 0, 1) * (r < 1))
    x, y = grid(512, 512)
    r, a = np.hypot(x, y), np.arctan2(y, x)
    u = (a / (2 * np.pi) + 0.5)
    ray = fbm(u * 22, np.zeros_like(u) + 0.5, 91, 3, 22) ** 2.6 * 2.4 + fbm(u * 60, np.zeros_like(u) + 3.5, 95, 2, 60) ** 4 * 1.2
    white(HUD / "rays.png", np.clip(ray * smooth(1.0, 0.25, r) * smooth(0.05, 0.45, r), 0, 1))


def lava():
    """Bar fill: tiles left to right."""
    w, h = 512, 64
    y, x = np.mgrid[0:h, 0:w]
    u, v = x / w * 16, y / h * 2
    warp = fbm(u, v, 101, 3, 16) - 0.5
    n = fbm(u + warp * 2.0, v * 1.4 + warp, 103, 5, 16)
    seam = np.clip(1 - np.abs(n * 2 - 1) * 2.4, 0, 1) ** 1.6
    t = y / h
    shade = 0.92 - 0.55 * np.abs(t - 0.38) ** 1.3 * 1.6
    white_hot = [(0.0, (70, 6, 10)), (0.35, (146, 16, 16)), (0.62, (214, 48, 24)), (0.85, (255, 128, 44)), (1.0, (255, 214, 130))]
    save(HUD / "lava.png", ramp((0.30 + 0.62 * seam + 0.22 * (n - 0.5)) * shade, white_hot), np.ones((h, w)), fill=False)


def smoke():
    """What lies behind words: ragged ink smoke with no edge anywhere. White, tinted by the HUD."""
    w, h = 1024, 256
    x, y = grid(w, h)
    x = x / (w / h)
    wx, wy = fbm(x * 4 + 3, y * 1.5 + 3, 111, 4) - 0.5, fbm(x * 4 + 30, y * 1.5 + 9, 113, 4) - 0.5
    px, py = x + wx * 0.34, y + wy * 1.15
    body = np.exp(-(np.abs(px) / 0.60) ** 3.2) * np.exp(-(np.abs(py) / 0.40) ** 2.0)
    tear = fbm(px * 5 + 8, py * 1.6 + 5, 115, 5)
    wisps = 1 - np.abs(fbm(px * 3.2, py * 2.2 + 2, 117, 5) * 2 - 1)
    a = body * (0.46 + 0.42 * smooth(0.2, 0.8, tear)) * (0.72 + 0.32 * wisps ** 2)
    edge = smooth(1.0, 0.72, np.abs(x)) * smooth(1.0, 0.62, np.abs(y))
    white(HUD / "smoke.png", np.clip(blur(a * edge, 9) * 1.1, 0, 1))
    # The line under a title: a scratch of ember, thickest in the middle.
    w, h = 1024, 48
    x, y = grid(w, h)
    x = x / (w / h)
    wob = (fbm(x * 9 + 5, np.zeros_like(x), 121, 3) - 0.5) * 0.30
    thick = 0.10 * (1 - np.abs(x)) ** 0.7 * (0.5 + 0.9 * fbm(x * 30 + 40, np.zeros_like(x), 123, 3))
    line = smooth(thick + 0.05, thick, np.abs(y - wob * (1 - np.exp(-(x / 0.08) ** 2))))
    second = smooth(0.09, 0.03, np.abs(y - wob * 1.4 - 0.30 * np.sign(x))) * smooth(0.52, 0.12, np.abs(x)) * 0.5
    gap = smooth(0.018, 0.034, np.abs(x))
    d = np.abs(x) * (w / h) + np.abs(y)
    gem = smooth(0.52, 0.44, d) * (1 - 0.75 * smooth(0.40, 0.34, d) * smooth(0.16, 0.22, d))
    white(HUD / "rule.png", np.clip(np.maximum(np.maximum(line, second) * gap * smooth(1.0, 0.55, np.abs(x)), gem), 0, 1))


def soul(x, y, size, seed):
    """A soul's flame, curling, held together by a pale heart. -> (shape, tone), both 0..1"""
    x, y = x / size, y / size
    lean = 0.20 * np.sin(y * 3.4 + 0.7) * smooth(-0.35, 0.9, y) + (fbm(x * 3, y * 2.2, seed, 3) - 0.5) * 0.18 * smooth(-0.6, 0.6, y)
    px, py = x - lean, y + 0.10
    bowl = 0.50 * np.sqrt(np.clip(1 - ((py + 0.28) / 0.50) ** 2, 0, 1))
    half = np.where(py > -0.28, 0.50 * np.clip(1 - (py + 0.28) / 1.12, 0, 1) ** 1.05, bowl)
    d = np.abs(px) - half
    # A second, smaller tongue off its shoulder.
    qx, qy = x - 0.40 - 0.16 * np.sin(y * 4.0 + 1.2), y + 0.02
    d = np.minimum(d, np.where(np.abs(qy) < 0.40, np.abs(qx) - 0.13 * np.sqrt(np.clip(1 - (qy / 0.42) ** 2, 0, 1)), 1.0))
    shape = smooth(0.035, -0.02, d) * (half + np.abs(qy) < 9)
    shape = np.where((half <= 0) & (np.abs(qy) >= 0.42), 0, shape)
    heart = np.exp(-(np.hypot(px * 1.15, (py + 0.34) * 0.9) / 0.27) ** 2)
    swirl = fbm(px * 4, py * 3 + 5, seed + 2, 4)
    return shape, 0.40 + 0.48 * smooth(-0.02, -0.30, d) * swirl + 0.62 * heart


def seated(x, y, size):
    """The flame with its middle at 0, 0, whichever way it curls."""
    shape, tone = soul(x, y, size, 131)
    solid, light = shape > 0.5, shape * tone  # the eye goes by its outline and by where it is brightest
    dx = 0.4 * 0.5 * (x[solid].min() + x[solid].max()) + 0.6 * np.average(x, weights=light)
    dy = 0.7 * 0.5 * (y[solid].min() + y[solid].max()) + 0.3 * np.average(y, weights=light)
    return soul(x + dx, y + dy, size, 131)


def souls():
    """Nox in a plain ring, Pure Nox (the soul of one born with magic) in a thorned one. Same size, same middle."""
    x, y = grid(256, 256)
    r, a = np.hypot(x, y), np.arctan2(y, x)
    ring = smooth(0.040, 0.018, np.abs(r - 0.715))
    turn = np.abs(((a / (2 * np.pi)) * 12 + 0.5) % 1 - 0.5) * 2
    big = (np.round(a / (2 * np.pi) * 12) % 3) == 0
    thorn = smooth(0.0, 0.06, np.where(big, 0.24, 0.13) * (1 - turn / np.where(big, 0.40, 0.30)) - np.maximum(r - 0.72, 0)) * (r > 0.70)
    bed = smooth(0.73, 0.68, r) * 0.62  # dark inside, so that it stands off whatever is behind it
    shape, t = seated(x, y, 0.66)
    for name, colors, halo in (("nox", SOUL, ring), ("pure_nox", PURE, np.maximum(ring, np.clip(thorn, 0, 1)))):
        solid = np.clip(np.maximum(shape, halo), 0, 1)
        lit = (0.66 if name == "pure_nox" else 0.52) + 0.10 * np.cos(a * 3)
        tone = np.where(halo > shape, lit, (0.10 if name == "pure_nox" else 0.02) + t * 0.95)
        glow = np.clip(blur(shape, 18) * 0.9 + blur(halo, 9) * 0.7, 0, 1)
        back = ramp(np.full_like(x, 0.55 if name == "pure_nox" else 0.45), colors) * glow[..., None]
        alpha = np.clip(solid + (1 - solid) * np.maximum(glow, bed), 0, 1)
        save(HUD / f"{name}.png", over(back / np.maximum(np.maximum(glow, bed), 1e-3)[..., None], ramp(tone, colors), solid), alpha, fill=False)


for job in (icons, frames, fire, lights, lava, smoke, souls):
    if not ONLY or job.__name__ in ONLY:
        job()
        print(job.__name__, "done", flush=True)
