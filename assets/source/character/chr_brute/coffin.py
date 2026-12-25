"""The coffin he drags about and swings: planks round a black inside, iron straps, rope, and what is left of
its last owner. Its own space, in metres: the bar he holds it by lies along X through the origin, the box hangs
from it along -Y, its lid faces +Z.

  build() -> [(vertices, triangles, along, kind)]
"""
import numpy as np

import shapes as S

WOOD, IRON, ROPE, BONE, DARK = "wood", "iron", "rope", "bone", "dark"
NECK = .165                     # from the bar to the box: a hand goes round the bar
LONG = 1.69
HEAD, SHOULDER, FOOT, AT = .23, .335, .19, .44      # half widths, and how far down the shoulders are
DEEP = .205                     # half its depth
OUTLINE = np.array([(-HEAD, -NECK), (HEAD, -NECK), (SHOULDER, -NECK - AT), (FOOT, -NECK - LONG), (-FOOT, -NECK - LONG), (-SHOULDER, -NECK - AT)])


def half(y):
    """Half its width at height y."""
    return np.interp(-y - NECK, [0, AT, LONG], [HEAD, SHOULDER, FOOT])


def face(sign, rng):
    """Lid or bottom: boards that run its length, sprung here, broken there."""
    out = []
    edges = np.linspace(-SHOULDER, SHOULDER, 7)
    edges[1:-1] += rng.uniform(-.014, .014, 5)
    for k, (a, b) in enumerate(zip(edges[:-1], edges[1:])):
        board = S.clip(S.clip(OUTLINE * [1.03, 1.0], 1, 0, b - .0025), -1, 0, -a - .0025)
        cuts = [(None, None)]
        if sign > 0 and k == 1:
            cuts = [(None, -.86), (-1.13, None)]                       # broken in: he looks out
        elif sign > 0 and k == 4:
            cuts = [(None, -1.30), (-1.42, None)]
        elif sign < 0 and k == 3:
            cuts = [(None, -.70), (-.88, None)]
        for top, low in cuts:
            q = board
            jag = rng.uniform(-.9, .9)
            if low is not None:
                q = S.clip(q, jag, -1, -low + jag * (a + b) / 2)
            if top is not None:
                q = S.clip(q, jag, 1, top + jag * (a + b) / 2)
            lift, tip = rng.uniform(0, .013), np.clip(rng.normal(0, .014), -.022, .022)
            M = np.stack([[1, 0, tip], [0, 1, rng.normal(0, .003)], [0, 0, sign]]).astype(float)
            out.append(S.slab(q, DEEP - .010, DEEP + .020 + lift, .0045, M, (0, 0, -sign * 0)))
    return out


def sides(rng):
    out = []
    for p, q in zip(OUTLINE, np.roll(OUTLINE, -1, 0)):
        d = q - p
        L = np.linalg.norm(d)
        d = d / L
        n = np.array([-d[1], d[0]])
        n = n if n @ ((p + q) / 2 - [0, -NECK - LONG / 2]) > 0 else -n
        edges = np.linspace(-DEEP, DEEP, 4) + np.r_[0, rng.uniform(-.015, .015, 2), 0]
        for a, b in zip(edges[:-1], edges[1:]):
            over = rng.uniform(-.008, .022, 2)
            box = np.array([(a + .002, -over[0]), (b - .002, -over[0]), (b - .002, L + over[1]), (a + .002, L + over[1])])
            M = np.array([[0, 0, 1], [d[0], d[1], 0], [n[0], n[1], 0]])
            out.append(S.slab(box, -.012, .016 + rng.uniform(0, .007), .004, M, (*p, 0)))
    return out


def strap(y, tall, rng):
    """An iron band round the box, with its rivets."""
    out, t, z = [], .007, DEEP + .031
    for sign in (1, -1):
        w0, w1 = half(y) + .030, half(y - tall) + .030
        out.append(S.slab([(-w0, y), (w0, y), (w1, y - tall), (-w1, y - tall)], z - .004, z + t, .0025, np.diag([1.0, 1, sign])))
        out += [S.dome(np.array([x, y - tall / 2, sign * (z + t)]), (0, 0, sign), .0125) for x in np.linspace(-.82, .82, 4) * min(w0, w1)]
        d = np.array([sign * (w1 - w0), -tall, 0])
        n = S.unit(np.array([tall, sign * 0 + (w1 - w0), 0]) * [sign, 1, 1])
        M = np.stack([[0, 0, 1], S.unit(d), n])
        L = np.linalg.norm(d)
        out.append(S.slab([(-z - t, 0), (z + t, 0), (z + t, L), (-z - t, L)], -.006, t, .0025, M, (sign * w0, y, 0)))
        out += [S.dome(np.array([sign * w0, y, 0]) + d * .5 + n * t + np.array([0, 0, k]), n, .0125) for k in (-.6 * z, .6 * z)]
    return out


def corners():
    """Iron angles on the head end, where the bar is bolted on."""
    out = []
    for sx in (-1, 1):
        for sz in (-1, 1):
            z = DEEP + .030
            out.append(S.slab([(sx * (HEAD + .026), -NECK + .020), (sx * (HEAD - .075), -NECK + .020), (sx * (HEAD - .075), -NECK - .055), (sx * (HEAD + .036), -NECK - .055)],
                              z - .004, z + .007, .0025, np.diag([1.0, 1, sz])))
            out.append(S.dome(np.array([sx * (HEAD - .02), -NECK - .02, sz * (z + .007)]), (0, 0, sz), .0115))
    for sx in (-1, 1):                                      # the feet of the bar: two plates across the end
        out.append(S.slab([(sx * .125 - .036, -.13), (sx * .125 + .036, -.13), (sx * .125 + .036, .13), (sx * .125 - .036, .13)], .016, .030, .003,
                          np.array([[1.0, 0, 0], [0, 0, 1], [0, 1, 0]]), (0, -NECK, 0)))
        out += [S.dome(np.array([sx * .125, -NECK + .030, z]), (0, 1, 0), .013) for z in (-.095, .095)]
    return out


def bar():
    """A square U of round iron, as thick as his fist can close on."""
    p = [(-.125, -NECK + .01, 0), (-.125, -.075, 0), (-.124, -.032, 0), (-.112, -.009, 0), (-.088, 0, 0), (-.045, .002, 0), (0, .003, 0)]
    p = np.array(p + [(-x, y, z) for x, y, z in p[-2::-1]])
    return [S.tube(p, np.where(np.abs(p[:, 0]) < .10, .0205, .0235), 10, up=(0, 0, 1))]


def grip(rng):
    """Cord wound round the bar where his fist goes, so that iron does not skin it."""
    a = np.arange(0, 12.5 * 2 * np.pi, 2 * np.pi / 8)
    x = np.linspace(-.080, .078, len(a)) + rng.normal(0, .0012, len(a))
    r = .0225 + rng.uniform(0, .0012, len(a))
    return [S.tube(np.stack([x, .003 + r * np.cos(a), r * np.sin(a)], 1), .0052, 5)]


def rope(y, turns, slope, rng, seed_z=1):
    """Rope wound round the box, sagging off its corners."""
    a = np.linspace(0, turns * 2 * np.pi, int(56 * turns) + 1)
    yy = y - a / (2 * np.pi) * .036 + slope * np.sin(a + .4)
    w, z = half(yy) + .036, DEEP + .040
    c, s = np.cos(a), np.sin(a)
    m = 1 / np.maximum(np.abs(c) ** 7 + np.abs(s) ** 7, 1e-9) ** (1 / 7)
    p = np.stack([c * m * w, yy + rng.normal(0, .0015, len(a)), s * m * z], 1)
    return S.tube(p, .0125, 8)


def build(seed=5):
    rng = np.random.default_rng(seed)
    out = []
    add = lambda kind, ps: out.extend((*p, kind) for p in ps)  # noqa: E731
    inner = OUTLINE + (np.array([0, -NECK - LONG / 2]) - OUTLINE) * [.05, .016]
    add(DARK, [S.slab(inner, -DEEP + .012, DEEP - .012, .003)])
    add(WOOD, face(1, rng) + face(-1, rng) + sides(rng))
    for y, tall in ((-NECK - .33, .062), (-NECK - .93, .058), (-NECK - 1.52, .055)):
        lean = np.radians(rng.uniform(-2.2, 2.2))                  # none of them sits straight
        M = np.array([[np.cos(lean), np.sin(lean), 0], [-np.sin(lean), np.cos(lean), 0], [0, 0, 1]])
        add(IRON, [((v - [0, y, 0]) @ M + [0, y, 0], *rest) for v, *rest in strap(y, tall, rng)])
    add(IRON, corners() + bar())
    add(ROPE, grip(rng))
    ends = np.array([[.29, -.80, DEEP + .05], [.27, -.90, DEEP + .060], [.255, -1.0, DEEP + .055], [.262, -1.10, DEEP + .062], [.25, -1.19, DEEP + .05]])
    add(ROPE, [rope(-.74, 2.0, .030, rng), rope(-1.24, 1.0, -.045, rng), S.tube(ends, np.array([.011, .012, .0115, .012, .016]), 7)])
    # an arm that got as far as the hole
    add(BONE, [S.bone((-.155, -1.09, DEEP - .06), (-.205, -.90, DEEP + .085), .0165), S.bone((-.125, -1.07, DEEP - .06), (-.150, -.92, DEEP + .070), .0135),
               *[S.spike((-.200 + k * .016, -.905 + abs(k) * .006, DEEP + .085), (-.225 + k * .034, -.985 - abs(k) * .008, DEEP + .100), .0062, (0, .012, .022), 6) for k in (-1.4, -.5, .4, 1.3)],
               S.bone((.10, -1.39, DEEP - .04), (.165, -1.31, DEEP + .055), .013)])
    nails = [(x, y) for y in (-NECK - .06, -NECK - 1.66) for x in (-.13, -.03, .08, .15)] + [(-.22, -.62), (.17, -.66), (.05, -1.2)]
    add(IRON, [S.dome(np.array([x, y, DEEP + .022]), (0, 0, 1), .0075, .9, 6) for x, y in nails])
    return out


if __name__ == "__main__":
    n = sum(len(f) for _, f, _, _ in build())
    V = np.concatenate([v for v, _, _, _ in build()])
    print("coffin", n, "triangles", V.min(0).round(3), V.max(0).round(3))
