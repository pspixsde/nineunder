"""The skill tree's pictures.

    python assets/source/ui/skills.py [--sheet file.png]      (numpy, Pillow)

Writes three sheets of 4 x 4 cells to assets/ui/hud; the orders are kEmblems and kSigns in game/include/skill_tree.hpp:
  skill_emblems.png       majors, the heart and the passive: molten, for what he owns
  skill_emblems_cold.png  the same as bare rock, for what he doesn't
  skill_signs.png         white signs for the minors: what one works on, and the small marks for how; tinted in the game
An emblem has to be told from the others at 70 pixels, a sign at 30: one solid shape, no line thinner than 0.12.
"""
import math
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

sys.path.insert(0, str(Path(__file__).resolve().parent))
from curses import arc, blur, curve, mirror, noise, small, smooth, spiral, tapered, turn  # noqa: E402  (ours, not Python's)

ROOT = Path(__file__).resolve().parents[3]
CELL, BIG = 256, 1024

LAVA = [(0.0, (10, 3, 3)), (0.25, (84, 13, 6)), (0.5, (214, 66, 14)), (0.72, (255, 146, 40)), (0.88, (255, 212, 112)), (1.0, (255, 246, 214))]
PYRE, MAGMA, ASH, WARD = (255, 120, 30), (226, 44, 20), (150, 130, 118), (226, 160, 62)


def move(p, dx=0.0, dy=0.0, k=1.0):
    return [(x * k + dx, y * k + dy) for x, y in p]


def flame(cx, cy, w, h, lean=0.0):
    """One tongue standing on (cx, cy)."""
    right = curve((0.0, 0.0), (0.34, 0.05), (0.50, 0.26), (0.40, 0.48), (0.20, 0.68), (0.16 + lean, 1.0))
    left = curve((0.16 + lean, 1.0), (-0.10 + 0.5 * lean, 0.80), (-0.18, 0.62), (-0.42, 0.44), (-0.50, 0.22), (-0.32, 0.04), (0.0, 0.0))
    return [(cx + x * w, cy + y * h) for x, y in right + left]


def ring(r, w, cx=0.0, cy=0.0):
    return [("line", arc(cx, cy, r, 0, 360, n=72), w)]


def shield(cx=0.0, cy=0.0, k=1.0):
    half = [(0.0, 0.94), (0.34, 0.84), (0.74, 0.86), (0.76, 0.30), (0.66, -0.20), (0.40, -0.62), (0.0, -0.98)]
    side = half[:3] + curve(*half[2:])
    return move(side + mirror(side), cx, cy, k)


def heart(cx=0.0, cy=0.0, k=1.0):
    half = curve((0.0, -0.90), (0.40, -0.50), (0.82, -0.02), (0.92, 0.40), (0.70, 0.74), (0.34, 0.76), (0.10, 0.56), (0.0, 0.36))
    return move(half + mirror(half)[1:], cx, cy, k)


def horn(k=1.0, dx=0.0, dy=0.0):
    """A ram's, on the right, curling round to its point; as a body and the ridges across it."""
    c = [(0.50 + (0.50 - 0.40 * t) * math.cos(math.radians(158 - 400 * t)), 0.30 + (0.50 - 0.40 * t) * math.sin(math.radians(158 - 400 * t))) for t in (i / 60 for i in range(61))]
    body = [("fill", move(tapered(c, 0.40, 0.09), dx, dy, k))]
    p = np.array(c)
    d = np.gradient(p, axis=0)
    d /= np.linalg.norm(d, axis=1, keepdims=True)
    ribs = []
    for i in range(5, 44, 6):
        w = 0.5 * (0.40 - 0.31 * i / 60) * 1.05
        n = np.array([-d[i][1], d[i][0]])
        ribs.append(("groove", move([tuple(p[i] - n * w), tuple(p[i] + d[i] * 0.03), tuple(p[i] + n * w)], dx, dy, k), 0.045 * k))
    return body, ribs


def flipped(steps):
    return [(kind, [(-x, y) for x, y in pts], *w) for kind, pts, *w in steps]


def ram(k=1.0, dx=0.0, dy=0.0, ribs=True):
    """His head from the front, lowered."""
    half = curve((0.0, 0.52), (0.26, 0.46), (0.38, 0.22), (0.30, -0.14), (0.20, -0.52), (0.14, -0.86), (0.0, -0.96))
    face = [("fill", move(half + mirror(half), dx, dy, k))]
    eye = [("cut", move([(0.09, 0.00), (0.30, 0.17), (0.27, -0.01), (0.15, -0.10)], dx, dy, k)), ("cut", move([(0.03, -0.66), (0.11, -0.56), (0.08, -0.74)], dx, dy, k))]
    body, rib = horn(k, 0.02 * k + dx, dy)
    mbody, mrib = horn(k, 0.02 * k - dx, dy)
    return body + flipped(mbody) + (rib + flipped(mrib) if ribs else []) + face + eye + [(a, [(2 * dx - x, y) for x, y in p]) for a, p in eye]


def crest(cx, cy, k):
    """A wave rolling to the right, its lip curling over."""
    outer = curve((-1.0, -0.62), (-0.78, -0.10), (-0.40, 0.42), (0.10, 0.68), (0.56, 0.60), (0.84, 0.26), (0.80, -0.08))
    inner = curve((0.80, -0.08), (0.62, 0.14), (0.40, 0.20), (0.18, 0.06), (0.12, -0.22), (0.30, -0.46), (0.62, -0.58), (1.0, -0.62))
    return move(outer + inner, cx, cy, k)


def arrow(pts, w, head):
    """A line with a point on its end."""
    (x0, y0), (x1, y1) = pts[-2], pts[-1]
    n = math.hypot(x1 - x0, y1 - y0)
    dx, dy = (x1 - x0) / n, (y1 - y0) / n
    tip = [(x1 + dx * head, y1 + dy * head), (x1 - dy * head * 0.95, y1 + dx * head * 0.95), (x1 + dy * head * 0.95, y1 - dx * head * 0.95)]
    return [("line", pts, w), ("fill", tip)]


def chevron(cx, cy, w, h, t, deg=0.0):
    p = [(-w, -h), (0.0, h), (w, -h)]
    return ("line", turn(move(p, cx, cy), deg, cx, cy), t)


def star(r0, r1, n, twist=0.0, cx=0.0, cy=0.0):
    rng = np.random.default_rng(n)
    p = []
    for i in range(2 * n):
        a = math.pi * i / n + twist
        r = r0 if i % 2 else r1 * (0.80 + 0.26 * rng.random())
        p.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return p


def emblems():
    """name -> (steps, colour behind it), in the order of the sheet."""
    out = {}
    # The last shot of the clip: a clot of rock going off.
    out["pyroclasm"] = ([("fill", star(0.52, 1.0, 11, 0.2)), ("cut", arc(0, 0, 0.60, 0, 360)), ("fill", arc(0, 0, 0.50, 0, 360)),
                         ("groove", [(-0.50, 0.16), (-0.20, 0.10), (-0.02, 0.24), (0.10, 0.50)], 0.07), ("groove", [(-0.20, 0.10), (-0.14, -0.18), (-0.34, -0.40)], 0.07),
                         ("groove", [(-0.14, -0.18), (0.18, -0.16), (0.50, -0.06)], 0.07), ("groove", [(0.18, -0.16), (0.16, -0.48)], 0.07)], PYRE)
    # Fire on fire: the stacks add up.
    out["kindling"] = ([("fill", flame(-0.56, -0.72, 0.66, 1.00, -0.10)), ("fill", flame(0.58, -0.72, 0.62, 0.86, 0.12)), ("groove", flame(0.0, -0.80, 0.98, 1.78), 0.10), ("fill", flame(0.0, -0.80, 0.98, 1.78)),
                        ("cut", flame(0.02, -0.66, 0.46, 0.84)), ("fill", flame(0.02, -0.62, 0.26, 0.50)), ("line", [(-0.86, -0.90), (0.86, -0.90)], 0.14)], PYRE)
    # The way the wave went, still molten, with fire along it.
    lane = curve((-0.86, -0.96), (-0.60, -0.50), (0.06, -0.30), (0.16, -0.04), (-0.16, 0.16), (-0.10, 0.44), (0.10, 0.62))
    back = curve((0.22, 0.58), (0.10, 0.42), (0.16, 0.26), (0.56, 0.02), (0.60, -0.34), (0.38, -0.62), (0.44, -0.96))
    out["molten_wake"] = ([("fill", lane + back), ("groove", curve((-0.22, -0.98), (-0.06, -0.62), (0.32, -0.36), (0.34, -0.02), (0.04, 0.22)), 0.09),
                           ("fill", flame(-0.62, -0.26, 0.60, 1.16)), ("fill", flame(0.70, 0.10, 0.44, 0.86, 0.1))], MAGMA)
    # Two of them, one behind the other.
    out["twin_flow"] = ([("fill", crest(-0.10, 0.36, 0.78)), ("groove", crest(0.08, -0.32, 0.92), 0.13), ("fill", crest(0.08, -0.32, 0.92)), ("groove", [(-0.62, -0.72), (-0.42, -0.34), (-0.10, -0.02), (0.20, 0.10)], 0.07),
                         ("groove", [(-0.36, -0.76), (-0.20, -0.46), (0.02, -0.26)], 0.06)], MAGMA)
    # Him at a run, the air torn behind him.
    body = [("line", [(0.20, 0.36), (-0.12, -0.16)], 0.40), ("fill", arc(0.40, 0.62, 0.20, 0, 360)), ("line", curve((0.32, 0.76), (0.18, 0.94), (0.38, 1.02), (0.50, 0.90)), 0.10), ("line", curve((0.52, 0.70), (0.66, 0.84), (0.80, 0.74), (0.74, 0.62)), 0.09),
            ("line", [(0.24, 0.40), (0.52, 0.10), (0.80, 0.26)], 0.17), ("line", [(0.12, 0.38), (-0.30, 0.36), (-0.46, 0.06)], 0.17), ("line", [(-0.08, -0.18), (0.34, -0.30), (0.24, -0.76), (0.44, -0.80)], 0.20),
            ("line", [(-0.14, -0.18), (-0.36, -0.54), (-0.80, -0.56), (-0.88, -0.42)], 0.19)]
    wind = [("fill", tapered([(-0.36, 0.66), (-1.0, 0.66)], 0.12, 0.02)), ("fill", tapered([(-0.62, 0.24), (-1.08, 0.24)], 0.12, 0.02)), ("fill", tapered([(-0.50, -0.14), (-1.04, -0.14)], 0.12, 0.02))]
    out["momentum"] = (body + wind, ASH)
    # Head down and through them.
    out["cinder_rush"] = (ram(0.98, 0.0, 0.04), ASH)
    # The shell goes off on every side.
    out["barrier_nova"] = ([("fill", star(0.70, 1.02, 14, 0.11)), ("cut", arc(0, 0, 0.73, 0, 360, n=60)), ("fill", shield(0.0, 0.0, 0.62)), ("groove", [(0.0, 0.46), (0.0, -0.46)], 0.07), ("groove", [(-0.34, 0.20), (0.0, 0.02), (0.34, 0.20)], 0.07)], WARD)
    # What hits the shield goes back where it came from.
    out["returning_fire"] = ([("fill", shield(-0.30, 0.0, 0.92)), ("groove", [(-0.30, 0.76), (-0.30, -0.80)], 0.08), ("groove", curve((0.98, -0.52), (0.42, -0.56), (0.10, -0.18), (0.18, 0.22), (0.60, 0.36)), 0.42)]
                             + arrow(curve((0.98, -0.52), (0.44, -0.54), (0.16, -0.18), (0.22, 0.20), (0.62, 0.34)), 0.19, 0.34), WARD)
    # The heart of the pyre.
    out["origin"] = ([("fill", flame(0.0, 0.16, 0.62, 0.92)), ("fill", flame(-0.40, 0.20, 0.36, 0.56, -0.1)), ("fill", flame(0.42, 0.20, 0.34, 0.50, 0.1)), ("groove", heart(0.0, -0.20, 0.80), 0.10), ("fill", heart(0.0, -0.20, 0.80)),
                      ("groove", [(0.02, 0.08), (-0.14, -0.18), (0.10, -0.36), (-0.04, -0.62), (0.0, -0.92)], 0.08), ("groove", [(-0.14, -0.18), (-0.46, -0.10)], 0.07), ("groove", [(0.10, -0.36), (0.40, -0.24)], 0.07)], PYRE)
    # His claws, and the fire he takes with them.
    talons = [tapered(curve(a, b, c, d), 0.27, 0.03) for a, b, c, d in (((-0.94, 0.52), (-0.74, 0.76), (-0.42, 0.66), (-0.20, 0.30)), ((-0.36, 1.00), (-0.06, 1.00), (0.12, 0.76), (0.08, 0.44)), ((0.40, 0.98), (0.66, 0.80), (0.62, 0.50), (0.36, 0.26)),
                                                                        ((0.98, 0.38), (0.96, 0.06), (0.74, -0.12), (0.44, -0.10)), ((-1.0, -0.12), (-0.90, -0.42), (-0.62, -0.46), (-0.36, -0.24)))]
    out["ember_harvest"] = ([("fill", flame(0.02, -0.94, 0.94, 1.20)), ("cut", flame(0.04, -0.82, 0.44, 0.60)), ("fill", flame(0.04, -0.80, 0.24, 0.34))] + [("groove", t, 0.12) for t in talons] + [("fill", t) for t in talons], PYRE)
    return out


def signs():
    """name -> steps, in the order of the sheet."""
    out = {}
    out["fireball"] = [("fill", arc(-0.30, -0.30, 0.52, 0, 360)), ("fill", curve((-0.70, 0.04), (-0.30, 0.36), (0.20, 0.44), (0.62, 0.98), (0.56, 0.50), (0.98, 0.62), (0.46, 0.14), (0.34, -0.30), (0.04, -0.70))), ("cut", arc(-0.34, -0.34, 0.22, 0, 360))]
    ball = lambda x, y: [("groove", arc(x, y, 0.40, 0, 360), 0.10), ("fill", arc(x, y, 0.40, 0, 360)), ("cut", arc(x - 0.10, y + 0.10, 0.12, 0, 360))]
    out["clip"] = ball(0.0, 0.48) + ball(-0.50, -0.38) + ball(0.50, -0.38)
    out["reload"] = arrow(arc(0, 0, 0.74, 40, 318, n=50), 0.22, 0.34) + [("fill", flame(0.0, -0.40, 0.56, 0.86))]
    out["fury"] = ram(0.96, 0.0, 0.02, ribs=False)
    out["heart"] = [("fill", heart(0.0, 0.06, 1.0)), ("cut", tapered(curve((-0.62, 0.32), (-0.52, 0.52), (-0.28, 0.56)), 0.12, 0.10))]
    out["wave"] = [("fill", crest(0.0, 0.06, 1.0)), ("line", [(-0.98, -0.78), (0.98, -0.78)], 0.17)]
    out["dash"] = [chevron(0.50, 0.0, 0.56, 0.36, 0.26, -90), chevron(0.02, 0.0, 0.56, 0.36, 0.26, -90), ("fill", tapered([(-0.40, 0.0), (-1.02, 0.0)], 0.22, 0.05)), ("fill", tapered([(-0.52, 0.46), (-0.98, 0.46)], 0.18, 0.05)), ("fill", tapered([(-0.52, -0.46), (-0.98, -0.46)], 0.18, 0.05))]
    out["scorch"] = [("line", [(-0.94, -0.74), (0.94, -0.74)], 0.20), ("fill", flame(0.0, -0.56, 0.66, 1.46)), ("fill", flame(-0.64, -0.56, 0.48, 0.92, -0.1)), ("fill", flame(0.66, -0.56, 0.46, 0.84, 0.1))]
    out["shield"] = [("fill", shield()), ("cut", [(0.05, 0.70), (0.58, 0.68), (0.58, 0.28), (0.48, -0.16), (0.30, -0.48), (0.05, -0.74)])]
    way = arrow([(0.0, 0.18), (0.0, 0.62)], 0.20, 0.34)
    out["ways"] = [(k, turn(p, d), *w) for d in (0, 90, 180, 270) for k, p, *w in way] + [("fill", arc(0, 0, 0.20, 0, 360))]
    out["embers"] = [("fill", flame(-0.34, -0.70, 0.82, 1.50)), ("cut", flame(-0.32, -0.56, 0.36, 0.62)), ("fill", arc(0.60, 0.50, 0.17, 0, 360)), ("fill", arc(0.40, 0.92, 0.12, 0, 360)), ("fill", arc(0.72, -0.08, 0.20, 0, 360)), ("fill", arc(0.52, -0.58, 0.15, 0, 360))]
    # How: sooner, longer, stronger, farther.
    out["sooner"] = ring(0.78, 0.24) + [("line", [(0.0, 0.44), (0.0, 0.0), (0.36, -0.18)], 0.22)]
    out["longer"] = [("line", [(-0.66, 0.84), (0.66, 0.84)], 0.24), ("line", [(-0.66, -0.84), (0.66, -0.84)], 0.24), ("fill", [(-0.56, 0.80), (0.56, 0.80), (0.10, 0.0), (0.56, -0.80), (-0.56, -0.80), (-0.10, 0.0)])]
    out["stronger"] = [chevron(0.0, 0.34, 0.72, 0.32, 0.30), chevron(0.0, -0.34, 0.72, 0.32, 0.30)]
    out["farther"] = arrow([(-0.52, 0.0), (0.42, 0.0)], 0.28, 0.50) + [("line", [(-0.86, 0.56), (-0.86, -0.56)], 0.24)]
    return out


# --- Pictures ----------------------------------------------------------------------------------
def draw(steps, unit, rough):
    """The shape as 0..1. `unit`: what a 1 in it is, in half cells. `rough`: how far its edge wanders."""
    im = Image.new("L", (BIG, BIG), 0)
    d = ImageDraw.Draw(im)
    k = BIG / 2 * unit
    at = lambda p: [(BIG / 2 + x * k, BIG / 2 - y * k) for x, y in p]
    for kind, pts, *w in steps:
        ink = 255 if kind in ("fill", "line") else 0
        if w:
            r = w[0] * k / 2
            if r < 1:
                continue
            q = at(pts)
            d.line(q, fill=ink, width=max(1, round(2 * r)), joint="curve")
            for x, y in (q[0], q[-1]):
                d.ellipse((x - r, y - r, x + r, y + r), fill=ink)
        else:
            d.polygon(at(pts), fill=ink)
    a = blur(np.asarray(im, float) / 255, 5)
    return smooth(0.40, 0.60, a + rough * (noise(41 + len(steps), 26, 3) - 0.5) * (a > 0.02))


def ramp(t):
    t = np.clip(t, 0, 1)
    return np.stack([np.interp(t, [s[0] for s in LAVA], [s[1][c] / 255 for s in LAVA]) for c in range(3)], -1)


def over(dst, rgb, a):
    a = np.clip(a, 0, 1)[..., None]
    return dst * (1 - a) + rgb * a


def screen(dst, rgb):
    return 1 - (1 - np.clip(dst, 0, 1)) * (1 - np.clip(rgb, 0, 1))


def fire(seed):
    """Tongues licking up, 0..1."""
    wide = np.asarray(Image.fromarray((noise(seed, 7, 5) * 255).astype(np.uint8)).resize((BIG, BIG * 3), Image.BICUBIC), float)[BIG:2 * BIG] / 255
    ridge = 1 - np.abs(wide * 2 - 1)
    return np.clip(0.45 * wide + 0.62 * ridge ** 2.4, 0, 1)


def emblem(args):
    """-> (molten, cold), both RGB filling the cell: the game cuts them round."""
    index, steps, colour = args
    seed = 300 + 17 * index
    s = draw(steps, 0.67, 0.30)
    y, x = np.mgrid[0:BIG, 0:BIG]
    x, y = (x + 0.5) / BIG * 2 - 1, 1 - (y + 0.5) / BIG * 2
    r = np.hypot(x, y)
    c = np.array(colour) / 255

    dome = 0.55 * blur(s, 9) + 0.45 * blur(s, 26)
    gy, gx = np.gradient(dome)
    lit = np.clip((gx + gy) * 70, -1, 1)  # from the upper left (rows run down)
    grain = noise(seed + 2, 12, 5)
    seam = np.clip(1 - np.abs(noise(seed + 5, 7, 4) * 2 - 1) * 3.6, 0, 1) ** 1.5
    deep = smooth(0.25, 1.0, blur(s, 20))

    # Molten: white hot inside, red at its edge, with a skin that has begun to set.
    glow = np.exp(-(np.hypot(x, y + 0.10) / 0.62) ** 2)
    back = ramp(0.08 + 0.30 * fire(seed) * glow + 0.16 * glow) * (0.45 + 0.75 * c) + 0.05 * c
    back = screen(back, blur(s, 60)[..., None] * c * 0.55)
    back = over(back, np.zeros(3), blur(s, 13) * 0.80 * (1 - s))
    heat = 0.50 + 0.34 * deep + 0.16 * lit + 0.18 * (grain - 0.5) + 0.12 * seam
    crust = smooth(0.52, 0.74, noise(seed + 9, 9, 4)) * (1 - seam)
    molten = over(back, ramp(heat - 0.20 * crust), s)
    molten = screen(molten, blur(s * np.clip(heat - 0.55, 0, 1) * 2, 16)[..., None] * np.array([1.0, 0.44, 0.10]) * 0.65)

    # Cold: the same thing standing out of dark rock.
    stone = 0.055 + 0.05 * (grain - 0.4) + 0.02 * glow
    stone = stone * (1 - 0.65 * blur(s, 16) * (1 - s))
    raised = 0.36 + 0.20 * lit + 0.17 * (grain - 0.5) + 0.05 * y
    edge = np.clip(blur(s, 3) - blur(s, 8), 0, 1) * np.clip(0.4 + lit, 0, 1)
    lum = np.clip(stone * (1 - s) + (raised + 0.7 * edge) * s, 0, 1)
    cold = lum[..., None] * (np.array([1.0, 0.95, 0.91]) * 0.88 + 0.12 * c)

    dark = (1 - 0.80 * smooth(0.62, 1.0, r))[..., None]
    return tuple(np.dstack([small(p[..., k]) for k in range(3)]) for p in (np.clip(molten, 0, 1) * dark, np.clip(cold, 0, 1) * dark))


def sign(args):
    """-> LA: worked metal, a little lighter at the top left."""
    index, steps = args
    s = draw(steps, 0.84, 0.10)
    gy, gx = np.gradient(0.5 * blur(s, 6) + 0.5 * blur(s, 18))
    y = np.linspace(1, -1, BIG)[:, None]
    lum = np.clip(0.84 + 0.20 * np.clip((gx + gy) * 60, -1, 1) + 0.07 * y + 0.10 * (noise(500 + index, 14, 4) - 0.5), 0, 1)
    return np.dstack([small(np.where(s > 0.01, lum, 0.84)), small(s)])


def main():
    hot, cold, marks = (np.zeros((CELL * 4, CELL * 4, n), np.uint8) for n in (3, 3, 4))
    marks[..., :3] = 214
    cell = lambda i: np.s_[i // 4 * CELL:(i // 4 + 1) * CELL, i % 4 * CELL:(i % 4 + 1) * CELL]
    big, little = emblems(), signs()
    with ProcessPoolExecutor(6) as pool:
        lit = pool.map(emblem, [(i, *v) for i, v in enumerate(big.values())])
        plain = pool.map(sign, list(enumerate(little.values())))
        for i, (a, b) in enumerate(lit):
            hot[cell(i)], cold[cell(i)] = a, b
        for i, a in enumerate(plain):
            marks[cell(i)] = np.dstack([a[..., 0]] * 3 + [a[..., 1]])
    for name, a in (("skill_emblems", hot), ("skill_emblems_cold", cold), ("skill_signs", marks)):
        Image.fromarray(a).save(ROOT / f"assets/ui/hud/{name}.png", optimize=True)
    print("emblems:", *big, "\nsigns:", *little)
    if "--sheet" in sys.argv:
        sheet(sys.argv[sys.argv.index("--sheet") + 1], hot, cold, marks, len(big), len(little))


def sheet(path, hot, cold, marks, n_big, n_small):
    """All of them large, and at the sizes of the tree."""
    out = Image.new("RGB", (1660, 900), (12, 10, 11))
    round_ = Image.new("L", (CELL, CELL), 0)
    ImageDraw.Draw(round_).ellipse((2, 2, CELL - 2, CELL - 2), fill=255)
    cut = lambda a, i: Image.fromarray(a[i // 4 * CELL:(i // 4 + 1) * CELL, i % 4 * CELL:(i % 4 + 1) * CELL])
    for i in range(n_big):
        for y, a, size in ((5, hot, 160), (175, cold, 160), (345, hot, 70), (425, cold, 70)):
            out.paste(cut(a, i).resize((size, size), Image.LANCZOS), (5 + i * 165, y), round_.resize((size, size), Image.LANCZOS))
    for i in range(n_small):
        im = cut(marks, i)
        tint = Image.new("RGB", (CELL, CELL), (255, 170, 84))
        for y, size in ((520, 100), (640, 34), (700, 22), (740, 15)):
            out.paste(tint.resize((size, size)), (5 + i * 108, y), im.getchannel("A").resize((size, size), Image.LANCZOS))
    out.save(path)


if __name__ == "__main__":
    main()
