"""The curses' stones and the signs cut into them.

    python assets/source/ui/curses.py [--sheet file.png]      (numpy, Pillow)

Writes two sheets of 4 x 4 cells in the order of `Curse` (game/include/curses.hpp); cell 12 is the empty socket:
  assets/ui/hud/curse_stones.png   dark stone with the sign cut into it, as it looks when nothing glows
  assets/ui/hud/curse_signs.png    grey: the light in the cut and along the rim, tinted by rank in the game
and the `rune` strokes of assets/data/curses.json: the same signs as lines, for the stones in the world.
A sign has to be told from the others at 30 pixels: one solid shape, no line thinner than 0.13.
"""
import json
import math
import re
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

ROOT = Path(__file__).resolve().parents[3]
CELL, BIG = 256, 1024
STONE = 0.80  # radius of a stone in its cell (curse_art.cpp kStone)
SIGN = 0.63   # a sign's unit, in stone radii


# --- Shapes: x right, y up, about -1..1 --------------------------------------------------------
def arc(cx, cy, r, a0, a1, ry=None, n=28):
    ry = r if ry is None else ry
    return [(cx + r * math.cos(math.radians(a0 + (a1 - a0) * i / n)), cy + ry * math.sin(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + 1)]


def curve(*p, n=14):
    """Smooth line through the points (Catmull-Rom)."""
    p = [p[0], *p, p[-1]]
    out = []
    for i in range(1, len(p) - 2):
        a, b, c, d = (np.array(q, float) for q in p[i - 1:i + 3])
        for k in range(n):
            t = k / n
            out.append(tuple(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3)))
    return out + [p[-1]]


def mirror(p):
    return [(-x, y) for x, y in reversed(p)]


def turn(p, deg, cx=0.0, cy=0.0):
    c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
    return [(cx + (x - cx) * c - (y - cy) * s, cy + (x - cx) * s + (y - cy) * c) for x, y in p]


def spiral(a0, turns, r0, r1, n=60):
    return [((r0 + (r1 - r0) * (i / n)) * math.cos(a0 + turns * 2 * math.pi * i / n), (r0 + (r1 - r0) * (i / n)) * math.sin(a0 + turns * 2 * math.pi * i / n)) for i in range(n + 1)]


def tapered(p, w0, w1):
    """A stroke that thins out from w0 to w1."""
    p = np.array(p, float)
    d = np.gradient(p, axis=0)
    d /= np.maximum(np.linalg.norm(d, axis=1, keepdims=True), 1e-6)
    nrm = np.stack([-d[:, 1], d[:, 0]], -1)
    w = np.linspace(w0, w1, len(p))[:, None] / 2
    return [tuple(q) for q in np.concatenate([p + nrm * w, (p - nrm * w)[::-1]])]


def signs():
    """name -> (steps, rune). Steps: fill / cut (a polygon), line / groove (points, width)."""
    out = {}
    # An hourglass whose sand hangs in the neck.
    glass = [(-0.62, 0.74), (0.62, 0.74), (0.56, 0.42), (0.11, 0.0), (0.56, -0.42), (0.62, -0.74), (-0.62, -0.74), (-0.56, -0.42), (-0.11, 0.0), (-0.56, 0.42)]
    out["stopped_count"] = ([("fill", glass), ("cut", [(-0.36, -0.24), (0.36, -0.24), (0.46, -0.60), (-0.46, -0.60)][::-1]), ("cut", [(-0.46, 0.60), (0.46, 0.60), (0.42, 0.45), (-0.42, 0.45)]),
                             ("line", [(-0.76, 0.84), (0.76, 0.84)], 0.22), ("line", [(-0.76, -0.84), (0.76, -0.84)], 0.22)],
                            [[(-0.76, 0.84), (0.76, 0.84)], [(-0.76, -0.84), (0.76, -0.84)], [(-0.58, 0.8), (-0.54, 0.42), (0, 0), (0.54, -0.42), (0.58, -0.8)], [(0.58, 0.8), (0.54, 0.42), (0, 0), (-0.54, -0.42), (-0.58, -0.8)]])
    # Three arms of a whirl.
    arms = [spiral(math.radians(90 + 120 * k), -0.62, 0.20, 0.98, 40) for k in range(3)]
    out["undertow"] = ([("fill", tapered(a, 0.40, 0.05)) for a in arms] + [("fill", arc(0, 0, 0.27, 0, 360)), ("cut", arc(0, 0, 0.12, 0, 360))], arms + [arc(0, 0, 0.2, 0, 360, n=14)])
    # A cowl with nobody in it.
    cowl = curve((-0.86, -0.90), (-0.74, -0.42), (-0.52, 0.02), (-0.50, 0.42), (-0.28, 0.80), (0.04, 0.98), (0.34, 0.76), (0.52, 0.40), (0.52, 0.02), (0.74, -0.42), (0.86, -0.90))
    face = curve((0.0, 0.62), (-0.27, 0.36), (-0.28, 0.02), (0.0, -0.30), (0.28, 0.02), (0.27, 0.36), (0.0, 0.62))
    out["empty_husk"] = ([("fill", cowl), ("cut", face), ("groove", [(0.0, -0.28), (-0.11, -0.52), (0.08, -0.68), (0.0, -0.96)], 0.12)], [cowl[::4] + [cowl[-1], cowl[0]], face[::5]])
    # Scales, one pan down.
    def pan(x, y):
        return [("fill", arc(x, y, 0.34, 180, 360, 0.30)), ("line", [(x - 0.30, y), (x, y + 0.46)], 0.09), ("line", [(x + 0.30, y), (x, y + 0.46)], 0.09)]
    out["sunk_pan"] = ([("line", [(0, 0.86), (0, -0.72)], 0.18), ("fill", [(-0.42, -0.90), (0.42, -0.90), (0.16, -0.62), (-0.16, -0.62)]), ("line", [(-0.66, 0.34), (0.66, 0.78)], 0.17),
                        ("fill", arc(0, 0.60, 0.17, 0, 360))] + pan(-0.64, -0.14) + pan(0.64, 0.30),
                       [[(0, 0.9), (0, -0.85)], [(-0.4, -0.85), (0.4, -0.85)], [(-0.64, 0.34), (0.64, 0.78)], [(-0.98, -0.14), (-0.64, 0.32), (-0.30, -0.14)] + arc(-0.64, -0.14, 0.34, 0, -180, 0.3, 8), [(0.30, 0.30), (0.64, 0.76), (0.98, 0.30)] + arc(0.64, 0.30, 0.34, 0, -180, 0.3, 8)])
    # Two links.
    def link(cx, cy, deg, a=0.50, b=0.30):
        d = a - b
        return turn([(cx + d + b * math.cos(t), cy + b * math.sin(t)) for t in np.linspace(-math.pi / 2, math.pi / 2, 14)] + [(cx - d + b * math.cos(t), cy + b * math.sin(t)) for t in np.linspace(math.pi / 2, 1.5 * math.pi, 14)], deg, cx, cy)
    one, two = link(-0.33, 0.33, 135, 0.60, 0.33), link(0.33, -0.33, 135, 0.60, 0.33)
    out["toll_link"] = ([("line", one + one[:2], 0.22), ("groove", two + two[:2], 0.36), ("line", two + two[:2], 0.22)], [one + one[:1], two + two[:1]])
    # The track of what never stopped.
    def toe(x, y, deg, r=0.17):
        return [("fill", turn(arc(x, y, r, 0, 360, r * 1.45), deg, x, y)), ("fill", turn([(x - 0.085, y + r * 1.62), (x + 0.085, y + r * 1.62), (x + 0.02, y + r * 1.62 + 0.27)], deg, x, y))]
    pad = curve((0.0, 0.04), (-0.30, -0.14), (-0.56, -0.50), (-0.42, -0.80), (0.0, -0.68), (0.42, -0.80), (0.56, -0.50), (0.30, -0.14), (0.0, 0.04))
    toes = [(-0.68, 0.02, 24), (-0.27, 0.40, 8), (0.27, 0.40, -8), (0.68, 0.02, -24)]
    out["endless_hunt"] = ([("fill", pad)] + [s for t in toes for s in toe(*t)], [pad[::7] + pad[:1]] + [turn(arc(x, y, 0.15, 0, 360, 0.24, 10), d, x, y) for x, y, d in toes])
    # A skull that bursts.
    skull = curve((-0.30, -0.42), (-0.52, -0.12), (-0.56, 0.24), (-0.34, 0.54), (0.0, 0.64), (0.34, 0.54), (0.56, 0.24), (0.52, -0.12), (0.30, -0.42))
    jaw = [(-0.30, -0.30), (0.30, -0.30), (0.26, -0.72), (-0.26, -0.72)]
    burst = [((1.04 if i % 2 == 0 else 0.70) * math.cos(math.radians(90 + 18 * i)), (1.04 if i % 2 == 0 else 0.70) * math.sin(math.radians(90 + 18 * i))) for i in range(20)]
    out["held_breath"] = ([("fill", burst), ("groove", skull + skull[:2], 0.24), ("groove", jaw + jaw[:2], 0.24), ("cut", skull), ("fill", skull), ("fill", jaw), ("cut", arc(-0.23, 0.08, 0.17, 0, 360, 0.19)),
                           ("cut", arc(0.23, 0.08, 0.17, 0, 360, 0.19)), ("cut", [(0, -0.08), (0.10, -0.30), (-0.10, -0.30)]), ("groove", [(-0.10, -0.52), (-0.10, -0.75)], 0.07), ("groove", [(0.10, -0.52), (0.10, -0.75)], 0.07)],
                          [skull[::9] + [(0.26, -0.72), (-0.26, -0.72), skull[0]], arc(-0.24, 0.06, 0.15, 0, 360, n=8), arc(0.24, 0.06, 0.15, 0, 360, n=8), burst + burst[:1]])
    # Four strokes and the one that closes them.
    tally = [[(x + 0.03 * (-1) ** i, 0.80 - 0.05 * (i % 2)), (x, -0.78 + 0.05 * (i % 3))] for i, x in enumerate((-0.63, -0.21, 0.21, 0.63))]
    close = [(-0.98, -0.52), (0.98, 0.52)]
    out["fifth_stroke"] = ([("line", t, 0.20) for t in tally] + [("groove", close, 0.42), ("line", close, 0.24)], tally + [close])
    # A shield of plates, washed by the river.
    shield = curve((0.0, 0.94), (0.36, 0.78), (0.78, 0.70), (0.74, 0.10), (0.48, -0.50), (0.0, -0.94))
    shield = shield + mirror(shield)[1:]
    wave = curve((-0.95, -0.02), (-0.62, 0.16), (-0.32, -0.02), (0.0, -0.18), (0.32, -0.02), (0.62, 0.16), (0.95, -0.02))
    out["rivers_crust"] = ([("fill", shield), ("groove", wave, 0.17), ("groove", [(x, y - 0.38) for x, y in wave], 0.13)], [shield[::9] + shield[:1], wave[::6]])
    # A heart that was broken and beats on.
    half = curve((0.0, -0.90), (0.40, -0.50), (0.80, -0.04), (0.92, 0.38), (0.72, 0.74), (0.36, 0.78), (0.10, 0.58), (0.0, 0.36))
    heart = half + mirror(half)[1:]
    crack = [(0.05, 0.60), (-0.16, 0.24), (0.14, 0.02), (-0.12, -0.28), (0.06, -0.56), (0.0, -0.95)]
    out["unfinished_sentence"] = ([("fill", heart), ("groove", crack, 0.15)], [heart[::8] + heart[:1], crack])
    # A cup, and the drop that goes into it.
    bowl = [(-0.62, 0.30), (0.62, 0.30)] + curve((0.62, 0.30), (0.54, -0.06), (0.30, -0.30), (0.10, -0.40)) + [(0.10, -0.66)] + curve((0.10, -0.66), (0.26, -0.78), (0.50, -0.92)) + [(-0.50, -0.92)] + curve((-0.50, -0.92), (-0.26, -0.78), (-0.10, -0.66)) + [(-0.10, -0.40)] + curve((-0.10, -0.40), (-0.30, -0.30), (-0.54, -0.06), (-0.62, 0.30))
    drop = [(0.0, 1.06)] + curve((0.0, 1.06), (-0.13, 0.80), (-0.24, 0.62), (-0.15, 0.44), (0.0, 0.40), (0.15, 0.44), (0.24, 0.62), (0.13, 0.80), (0.0, 1.06))
    out["sinners_thirst"] = ([("fill", bowl), ("cut", arc(0, 0.30, 0.50, 180, 360, 0.16) + [(0.5, 0.40), (-0.5, 0.40)]), ("fill", drop)], [bowl[::5] + bowl[:1], drop[::9]])
    # An urn with the marks of the hand that held it.
    side = curve((0.24, 0.56), (0.56, 0.34), (0.68, 0.0), (0.50, -0.48), (0.24, -0.78)) + [(0.36, -0.94)]
    urn = [(-0.42, 0.94), (-0.16, 0.86), (0.02, 0.96), (0.20, 0.84), (0.42, 0.94), (0.36, 0.80), (0.24, 0.72)] + side + mirror(side) + [(-0.24, 0.72), (-0.36, 0.80)]
    ears = [curve((0.26, 0.68), (0.66, 0.82), (0.92, 0.56), (0.66, 0.24)), curve((-0.26, 0.68), (-0.66, 0.82), (-0.92, 0.56), (-0.66, 0.24))]
    rips = [curve((x + 0.20, 0.34), (x + 0.04, 0.0), (x - 0.18, -0.46)) for x in (-0.28, 0.02, 0.32)]
    out["collectors_grip"] = ([("fill", urn)] + [("line", e, 0.13) for e in ears] + [("cut", tapered(r, 0.15, 0.04)) for r in rips], [urn[::3] + urn[:1]] + [e[::6] + e[-1:] for e in ears] + [r[::6] + r[-1:] for r in rips])
    return out


# --- Pictures ----------------------------------------------------------------------------------
def draw(steps):
    im = Image.new("L", (BIG, BIG), 0)
    d = ImageDraw.Draw(im)
    k = BIG / 2 * STONE * SIGN
    at = lambda p: [(BIG / 2 + x * k, BIG / 2 - y * k) for x, y in p]
    for kind, pts, *w in steps:
        ink = 255 if kind in ("fill", "line") else 0
        if w:
            r = w[0] * k / 2
            d.line(at(pts), fill=ink, width=max(1, round(2 * r)), joint="curve")
            for x, y in (at(pts)[0], at(pts)[-1]):
                d.ellipse((x - r, y - r, x + r, y + r), fill=ink)
        else:
            d.polygon(at(pts), fill=ink)
    # Cut by hand: the edge wanders a little, and here and there a chip is gone.
    a = blur(np.asarray(im, float) / 255, 7)
    return smooth(0.42, 0.58, a + 0.30 * (noise(77 + len(steps), 26, 3) - 0.5) * (a > 0.02))


def blur(a, r):
    return np.asarray(Image.fromarray((np.clip(a, 0, 1) * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(r)), float) / 255


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def noise(seed, cells, octaves=4):
    rng, out, amp = np.random.default_rng(seed), np.zeros((BIG, BIG)), 1.0
    for o in range(octaves):
        n = cells * 2 ** o + 1
        out += amp * np.asarray(Image.fromarray((rng.random((n, n)) * 255).astype(np.uint8)).resize((BIG, BIG), Image.BICUBIC), float) / 255
        amp *= 0.5
    return out / (2 - 0.5 ** (octaves - 1))


def stone(seed, sign):
    """-> (rgb, alpha) of the dark stone and the light (alpha) in it."""
    rng = np.random.default_rng(seed)
    y, x = np.mgrid[0:BIG, 0:BIG]
    x, y = (x + 0.5) / BIG * 2 - 1, 1 - (y + 0.5) / BIG * 2
    # Knapped to a rough disc: as many flat blows as it took.
    n = 11
    edge = np.full_like(x, 9.0)
    lean = np.zeros_like(x)
    for i in range(n):
        a = 2 * math.pi * (i + 0.45 * rng.random()) / n
        far = STONE * (0.93 + 0.07 * rng.random()) - (x * math.cos(a) + y * math.sin(a))
        lean = np.where(far < edge, math.cos(a - math.radians(125)), lean)
        edge = np.minimum(edge, far)
    edge = edge + 0.018 * (noise(seed + 1, 14, 3) - 0.5)
    alpha = smooth(-0.006, 0.006, edge)
    flat = smooth(0.105, 0.125, edge)  # the face inside the bevel
    grain = noise(seed + 2, 10, 5)
    face = 0.125 + 0.10 * (grain - 0.5) + 0.05 * (y - x)
    bevel = 0.17 + 0.17 * lean + 0.12 * (grain - 0.5)
    lum = 1.25 * bevel * (1 - flat) + face * flat
    lum += 0.16 * np.exp(-((edge - 0.115) / 0.012) ** 2) * np.clip(0.4 + lean, 0, 1)  # the worn edge of the face
    if sign is not None:
        gy, gx = np.gradient(blur(sign, 7))
        cut = np.clip((gx + gy) * 26, -1, 1)  # lit from the upper left: that wall lies in shadow, the far one catches it
        lum = lum * (1 - 0.80 * sign) + 0.30 * np.clip(-cut, 0, 1) * (1 - 0.3 * sign) - 0.10 * np.clip(cut, 0, 1)
        lum *= 1 - 0.45 * np.clip(blur(sign, 26) - sign, 0, 1)
    else:  # the socket: hollowed out, waiting
        lum = np.where(edge > 0.14, 0.035 + 0.07 * smooth(0.34, 0.14, edge) * grain + 0.05 * smooth(0.22, 0.14, edge) * np.clip(-lean, 0, 1), 0.65 * lum)
    tint = np.array([1.0, 0.93, 0.93])
    rgb = np.clip(lum, 0, 1)[..., None] * tint
    if sign is None:
        return rgb, alpha * 0.92, np.zeros_like(x), np.ones_like(x)
    core = smooth(0.35, 0.8, sign)
    light = np.clip(core + 0.42 * blur(sign, 22) * alpha + 0.20 * blur(sign, 60) * alpha, 0, 1)
    rim = np.exp(-((edge - 0.012) / 0.014) ** 2) * 0.75
    # Hot in the middle of a stroke, duller where it meets the stone, with a dark skin that has cracked open.
    skin = 1 - np.abs(noise(seed + 5, 9, 4) * 2 - 1) ** 0.8
    heat = np.clip(0.42 + 0.58 * smooth(0.30, 0.98, blur(sign, 17)) * (0.80 + 0.24 * skin), 0, 1)
    heat = np.maximum(heat, 1 - smooth(0.2, 0.5, core))  # its glow on the stone keeps the colour
    return rgb, alpha, np.clip(np.maximum(light, rim * alpha), 0, 1), heat


def small(a):
    return np.asarray(Image.fromarray((np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8)).resize((CELL, CELL), Image.LANCZOS))


def main():
    order = [d["id"] for d in json.loads((ROOT / "assets/data/curses.json").read_text("utf8"))["curses"]]
    made = signs()
    stones, lights = np.zeros((CELL * 4, CELL * 4, 4), np.uint8), np.zeros((CELL * 4, CELL * 4, 4), np.uint8)
    stones[..., :3], lights[..., :3] = 24, 255
    for i, name in enumerate(order + [None]):
        rgb, a, light, heat = stone(900 + 31 * i, draw(made[name][0]) if name else None)
        at = np.s_[i // 4 * CELL:(i // 4 + 1) * CELL, i % 4 * CELL:(i % 4 + 1) * CELL]
        solid = a[..., None] > 0.02
        stones[at] = np.dstack([small(np.where(solid, rgb, 0.10)[..., c]) for c in range(3)] + [small(a)])
        lights[at] = np.dstack([small(heat)] * 3 + [small(light)])
    for name, a in (("curse_stones", stones), ("curse_signs", lights)):
        Image.fromarray(a, "RGBA").save(ROOT / f"assets/ui/hud/{name}.png", optimize=True)
    path = ROOT / "assets/data/curses.json"
    text = path.read_text("utf8")
    for name in order:
        strokes = json.dumps([[round(min(max(float(v), -1.0), 1.0), 2) for p in s for v in p] for s in made[name][1]])
        text, n = re.subn(r'("id": "%s",.*?"rune": )\[\[.*?\]\]' % name, lambda m: m.group(1) + strokes, text, count=1, flags=re.S)
        assert n == 1, name
    path.write_text(text, "utf8", newline="\n")
    if "--sheet" in sys.argv:
        sheet(sys.argv[sys.argv.index("--sheet") + 1], Image.fromarray(stones, "RGBA"), Image.fromarray(lights, "RGBA"))


def sheet(path, stones, lights):
    """All of them as the game draws them: large, and at the sizes of the HUD."""
    ranks = ((200, 194, 184), (118, 200, 255), (255, 74, 62))
    out = Image.new("RGB", (1500, 860), (52, 54, 56))

    def put(i, x, y, size, rank, lit):
        box = (i % 4 * CELL, i // 4 * CELL, (i % 4 + 1) * CELL, (i // 4 + 1) * CELL)
        px = round(size / STONE)
        s, l = (im.crop(box).resize((px, px), Image.LANCZOS) for im in (stones, lights))
        out.paste(s, (x, y), s)
        c = tuple(round(a * (1 - lit) + b * lit) for a, b in zip((92, 86, 84), ranks[rank]))
        g = np.asarray(l, float)
        hot = np.array(c) + (255 - np.array(c)) * 0.08 * lit
        ink = np.clip(g[..., :1] / 255 * hot, 0, 255).astype(np.uint8)
        out.paste(Image.fromarray(ink), (x, y), l.getchannel("A"))

    for i in range(13):
        put(i, 10 + i % 7 * 212, 10 + i // 7 * 212, 160, i % 3, 1.0)
        for row, (size, lit) in enumerate(((72, 1.0), (72, 0.0), (45, 1.0), (30, 1.0))):
            put(i, 10 + i * 112, (440, 540, 640, 710)[row], size, i % 3 if row < 3 else 0, lit)
    out.save(path)


if __name__ == "__main__":
    main()
