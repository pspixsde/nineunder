"""Tileable surface textures for Arena I, authored from noise (numpy + Pillow, no source photos).

    python assets/source/env/textures.py [name ...]

Writes assets/textures/env/<name>_{albedo,normal,orm}.jpg. Every map starts as a height field in
metres; the normal map and cavity (ORM red, also the height puddles fill by) come from it, so the
three always agree. Normals are glTF / OpenGL style (green up).
"""
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np
from PIL import Image

OUT = Path(__file__).resolve().parents[2] / 'textures' / 'env'
HEIGHTS = Path(__file__).resolve().parents[3] / 'build' / 'env'


class Tile:
    """An n x n tile covering `metres`. All helpers wrap at its edges."""

    def __init__(self, n, metres, seed):
        self.n, self.metres, self.px = n, metres, metres / n
        self.rng = np.random.default_rng(seed)
        f = np.fft.fftfreq(n, 1 / n).astype('f4')
        self.freq = np.hypot(f[:, None], f[None, : n // 2 + 1])
        self.y, self.x = np.mgrid[0:n, 0:n].astype('f4') / n

    def noise(self, lo, hi, slope=1.0):
        """Fractal noise between `lo` and `hi` cycles per tile, 0..1-ish (mean .5, sd .17)."""
        spec = np.fft.rfft2(self.rng.standard_normal((self.n, self.n)).astype('f4'))
        f = np.maximum(self.freq, 1e-3)
        spec *= f ** -(slope + .0) * (self.freq >= lo) * np.exp(-(self.freq / hi) ** 4)
        a = np.fft.irfft2(spec, s=(self.n, self.n)).astype('f4')
        return .5 + a / a.std() * .17

    def blur(self, a, metres):
        k = self.freq * (metres / self.metres)
        return np.fft.irfft2(np.fft.rfft2(a) * np.exp(-19.7 * k * k), s=a.shape).astype('f4')

    def warp(self, a, amount, lo=2, hi=24):
        dx, dy = [(self.noise(lo, hi) - .5) * amount / self.px for _ in range(2)]
        return self.sample(a, self.x * self.n + dx, self.y * self.n + dy)

    def sample(self, a, x, y):
        x0, y0 = np.floor(x).astype(int), np.floor(y).astype(int)
        fx, fy = (x - x0).astype('f4'), (y - y0).astype('f4')
        x1, y1 = (x0 + 1) % self.n, (y0 + 1) % self.n
        x0, y0 = x0 % self.n, y0 % self.n
        return ((a[y0, x0] * (1 - fx) + a[y0, x1] * fx) * (1 - fy) +
                (a[y1, x0] * (1 - fx) + a[y1, x1] * fx) * fy)

    def cells(self, nx, ny, jitter=.8, stagger=False, warp=0.0):
        """Voronoi over a jittered nx x ny grid: distance to the border (metres), cell id, centre offset."""
        jx, jy = self.rng.random((2, ny, nx)).astype('f4') * jitter + (1 - jitter) / 2
        x, y = self.x, self.y
        if warp:
            x = x + (self.noise(3, 30) - .5) * warp / self.metres
            y = y + (self.noise(3, 30) - .5) * warp / self.metres
        gx, gy = x * nx, y * ny
        cx, cy = np.floor(gx).astype(int), np.floor(gy).astype(int)
        sx, sy = self.metres / nx, self.metres / ny
        best = np.full(x.shape, 1e9, 'f4')
        ident = np.zeros(x.shape, int)
        bx, by = np.zeros_like(best), np.zeros_like(best)
        offs = [(i, j) for j in range(-1, 2) for i in range(-2, 3)]

        def site(i, j):
            r, c = (cy + j) % ny, (cx + i) % nx
            shift = ((cy + j) % 2) * .5 if stagger else 0
            return ((cx + i + jx[r, c] + shift - gx) * sx, (cy + j + jy[r, c] - gy) * sy, r * nx + c)

        for i, j in offs:
            dx, dy, k = site(i, j)
            d = dx * dx + dy * dy
            m = d < best
            best[m], ident[m], bx[m], by[m] = d[m], k[m], dx[m], dy[m]
        edge = np.full(x.shape, 1e9, 'f4')
        for i, j in offs:
            dx, dy, k = site(i, j)
            ex, ey = dx - bx, dy - by
            ln = np.hypot(ex, ey)
            m = (k != ident) & (ln > 1e-6)
            d = ((dx + bx) * .5 * ex + (dy + by) * .5 * ey) / np.maximum(ln, 1e-6)
            edge[m] = np.minimum(edge[m], d[m])
        return edge, ident, (bx, by)

    def courses(self, rows, widths, warp=.05, corner=.03):
        """Coursed masonry: rows of uneven height, blocks of uneven width, corners rounded.
        Distance to the joint (metres, negative in the joint) and block id."""
        x = self.x + (self.noise(3, 26) - .5) * warp / self.metres
        y = self.y + (self.noise(3, 26) - .5) * warp / self.metres
        hs = .62 + self.rng.random(rows) * .76
        lines = np.concatenate(([0], np.cumsum(hs / hs.sum())))
        yy = y % 1
        r = np.clip(np.searchsorted(lines, yy, side='right') - 1, 0, rows - 1)
        ident, dx, dy = np.zeros(r.shape, int), np.zeros(r.shape, 'f4'), np.zeros(r.shape, 'f4')
        hx, hy = np.zeros(r.shape, 'f4'), np.zeros(r.shape, 'f4')
        base = 0
        for k in range(rows):
            m = r == k
            cuts = []
            while sum(cuts) < self.metres - widths[0] * .5:
                cuts.append(self.rng.uniform(*widths))
            c = np.concatenate(([0], np.cumsum(np.array(cuts) / sum(cuts))))
            xx = (x[m] + self.rng.random()) % 1
            i = np.clip(np.searchsorted(c, xx, side='right') - 1, 0, len(cuts) - 1)
            ident[m] = base + i
            dx[m], hx[m] = xx - (c[i] + c[i + 1]) / 2, (c[i + 1] - c[i]) / 2
            dy[m], hy[m] = yy[m] - (lines[k] + lines[k + 1]) / 2, (lines[k + 1] - lines[k]) / 2
            base += len(cuts)
        M = self.metres
        qx, qy = abs(dx) * M - hx * M + corner, abs(dy) * M - hy * M + corner
        d = corner - np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) - np.minimum(np.maximum(qx, qy), 0)
        return d, ident

    def per_cell(self, ident):
        return self.rng.random(ident.max() + 1).astype('f4')[ident]

    def pits(self, count, radius, depth):
        """Bowl-shaped pores of about `radius` metres, sparsely filled."""
        e, k, (bx, by) = self.cells(count, count, 1.0)
        r = radius * (.35 + self.per_cell(k)) * (self.per_cell(k) < .5)
        return -depth * ss(1, .2, np.hypot(bx, by) / np.maximum(r, 1e-5))

    def cracks(self, count, width, keep=.5, warp=.12):
        """Meandering cracks along warped cell borders, broken up so they start and stop."""
        e, _, _ = self.cells(count, count, .95, warp=warp)
        gate = ss(1 - keep - .08, 1 - keep + .12, self.noise(1, 8))
        return ss(width, width * .15, e + (self.noise(20, 200) - .5) * width * 1.4) * gate


def ss(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def mix(a, b, t):
    return a + (b - a) * (t[..., None] if np.ndim(a) == 3 or np.ndim(a) == 1 else t)


def rgb(*c):
    return np.array(c, 'f4')


def ramp(t, *stops):
    """Colour ramp (sRGB 0..1 stops, evenly spaced)."""
    t = np.clip(t, 0, 1) * (len(stops) - 1)
    k = np.minimum(t.astype(int), len(stops) - 2)
    s = np.array(stops, 'f4')
    return s[k] + (s[k + 1] - s[k]) * (t - k)[..., None]


def save(t, name, height, colour, rough, metal=None, cavity=1.0, bump=1.0):
    h = height.astype('f4')
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) / (2 * t.px) * bump
    dy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) / (2 * t.px) * bump   # image rows run down
    nz = 1 / np.sqrt(1 + dx * dx + dy * dy)
    normal = np.dstack((-dx * nz, dy * nz, nz)) * .5 + .5
    # Cavity: how far each point lies under its surroundings, at three scales.
    ao = np.zeros_like(h)
    for r, w in ((.01, .8), (.04, .9), (.15, .6)):
        ao += w * np.clip((t.blur(h, r) - h) / (r * .35), -.35, 1)
    ao = np.clip(.88 - ao * .75 * cavity, 0, 1)
    shade = np.clip(.45 + .62 * ao, 0, 1.08)[..., None]
    colour = np.clip(colour * shade, 0, 1)
    orm = np.dstack((ao, np.clip(rough, .03, 1), np.zeros_like(h) if metal is None else metal))
    OUT.mkdir(parents=True, exist_ok=True)
    for kind, a, q in (('albedo', colour, 90), ('normal', normal, 93), ('orm', orm, 88)):
        im = Image.fromarray((a * 255 + .5).astype('u1'))
        if kind == 'orm' and t.n > 1024:
            im = im.resize((t.n // 2, t.n // 2), Image.BOX)
        im.save(OUT / f'{name}_{kind}.jpg', quality=q, subsampling=0 if kind != 'albedo' else 2)
    return name


# ---- Materials ------------------------------------------------------------------------------------

def limestone():
    """Weathered grey marble / limestone: columns, copings, dressed blocks. 2 m."""
    t = Tile(2048, 2.0, 11)
    broad, mid, fine = t.noise(1, 8, 1.2), t.noise(4, 60, 1.3), t.noise(40, 700, .9)
    crack = t.cracks(5, .006, .4)
    hair = t.cracks(11, .0028, .35)
    spall = ss(.62, .80, t.noise(3, 70, 1.6))               # flaked-off skin
    pores = t.warp((t.pits(80, .006, .0025) + t.pits(26, .013, .003)) * ss(.55, .8, t.noise(2, 20)), .012, 20, 90)
    h = (broad - .5) * .012 + (mid - .5) * .014 + (fine - .5) * .0030 + pores * .25 - spall * .004 - crack * .012 - hair * .003
    c = ramp(broad * .5 + mid * .5, (.44, .44, .43), (.57, .565, .545), (.67, .665, .64))
    c = mix(c, rgb(.55, .52, .46), spall * .45)
    streak = t.blur(t.sample(t.noise(8, 80, .8), t.x * t.n, t.y * t.n * .12 // 1 % t.n), .01)
    c = mix(c, rgb(.30, .305, .30), ss(.52, .85, streak) * .4)       # rain streaks
    c = mix(c, rgb(.37, .345, .285), ss(.52, .86, t.noise(1, 24, 1.3)) * .55)  # ochre grime
    c = mix(c, rgb(.27, .285, .25), ss(.60, .95, t.noise(2, 60, 1.25)) * .42)  # dark lichen
    c = mix(c, rgb(.70, .70, .66), ss(.68, .90, t.noise(6, 120, 1.0)) * .30)  # pale lichen
    c = mix(c, rgb(.13, .125, .12), np.maximum(crack, hair * .6) * .8)
    c *= (.9 + .2 * fine)[..., None]
    return save(t, 'limestone', h, c, .80 + .14 * mid - .08 * broad + .1 * spall, cavity=.38)


def rubble():
    """The great wall: coursed cobbles and brick patches in deep, washed-out mortar. 3.77 m."""
    t = Tile(2048, 3.77, 21)
    e, k = t.courses(21, (.16, .42), warp=.075, corner=.05)
    lum, hue, prou, gone = [t.per_cell(k) for _ in range(4)]
    wob = (t.noise(20, 200) - .5)
    joint = .004 + .006 * lum
    stone = ss(joint * .2, joint + .024, e + wob * .020)
    stone_h = stone * (.026 + .034 * prou) + (t.noise(12, 160, 1.2) - .5) * .022 * stone
    face = t.noise(30, 500, 1.1)
    c = ramp(lum, (.32, .315, .30), (.45, .435, .405), (.55, .53, .49))
    c = mix(c, rgb(.47, .385, .305), ss(.62, .9, hue) * .7)
    c = mix(c, rgb(.33, .355, .37), ss(.3, .05, hue) * .6)
    # Brick patches, courses 8 cm, running bond.
    rows, cols = 46, 15
    y = t.y * rows + (t.noise(2, 12) - .5) * .5
    r = np.floor(y).astype(int) % rows
    x = t.x * cols + (r % 2) * .5 + t.rng.random(rows)[r] * .18 + (t.noise(8, 60) - .5) * .12
    bk = r * cols + np.floor(x).astype(int) % cols
    bx, by = (.5 - abs(x % 1 - .5)) * t.metres / cols, (.5 - abs(y % 1 - .5)) * t.metres / rows
    be = np.minimum(bx, by) + wob * .008
    brick = ss(.003, .013, be)
    blum, bout = t.per_cell(bk), t.per_cell(bk)
    missing = ss(.10, .06, bout)
    brick_h = brick * (.022 + .016 * bout) * (1 - missing) + (face - .5) * .010 * brick
    bc = ramp(blum, (.27, .195, .165), (.385, .275, .225), (.47, .365, .30))
    bc = mix(bc, rgb(.40, .36, .32), ss(.45, .75, t.noise(6, 120)) * .6)
    # Whole stones give way to brick, so the edge of a patch is toothed.
    where = t.noise(2, 7, 1.0)
    centre = (np.bincount(k.ravel(), where.ravel()) / np.maximum(np.bincount(k.ravel()), 1)).astype('f4')
    patch = ss(.60, .61, centre[k])
    h = mix(stone_h, brick_h + .012, patch)
    c = mix(c, bc, patch)
    solid = mix(stone, brick * (1 - missing), patch)
    # Mortar, crumbled back.
    sand = t.noise(60, 900, .6)
    mortar = ramp(sand, (.27, .255, .23), (.40, .38, .345))
    h = h + (1 - solid) * ((sand - .5) * .006 + (t.noise(6, 60) - .5) * .016)
    c = mix(mortar, c, solid)
    c *= (.84 + .32 * face)[..., None]
    chips = t.pits(70, .016, .008) + t.pits(150, .007, .003)
    h += chips * solid - t.cracks(4, .012, .3) * .03
    c = mix(c, rgb(.20, .205, .185), ss(.56, .80, t.noise(2, 60, 1.0)) * .55)
    streak = t.sample(t.noise(10, 90, .8), t.x * t.n, np.floor(t.y * t.n * .125))
    c = mix(c, rgb(.19, .19, .185), ss(.56, .85, t.blur(streak, .012)) * .4)
    HEIGHTS.mkdir(parents=True, exist_ok=True)      # kit.py displaces the wall's mesh by this
    np.save(HEIGHTS / 'rubble_height.npy', t.blur(h - h.min(), .03)[::4, ::4])
    return save(t, 'rubble', h, c, .84 + .1 * face, cavity=.85)


def mud():
    """Trodden mud and ash with grit and pebbles: the ground between the flagstones. 3 m."""
    t = Tile(2048, 3.0, 31)
    broad, lump, grit = t.noise(1, 6, 1.2), t.noise(6, 90, 1.4), t.noise(120, 900, .5)
    h = (broad - .5) * .035 + (lump - .5) * .040 + (grit - .5) * .004
    c = ramp(lump * .55 + broad * .45, (.17, .155, .135), (.255, .235, .205), (.335, .315, .28))
    c = mix(c, rgb(.36, .355, .335), ss(.60, .78, t.noise(3, 60, 1.0)) * .55)      # ash dust
    dry = ss(.56, .72, t.noise(1, 6, 1.2))
    e, k, _ = t.cells(30, 30, 1.0, warp=.07)                                       # drying cracks
    crack = ss(.0055, .001, e + (grit - .5) * .004) * dry
    crack *= ss(.4, .6, t.noise(8, 60))
    h -= crack * .006
    c = mix(c, rgb(.13, .12, .105), crack * .45)
    rough = .93 - .1 * (1 - dry) * ss(.5, .3, lump)
    for cells, size, share in ((150, .007, .35), (66, .015, .30), (26, .034, .20)):  # grit to stones
        e, k, (bx, by) = t.cells(cells, cells, .9)
        r = size * (.5 + .7 * t.per_cell(k)) * (t.per_cell(k) < share * 1.6 * ss(.35, .65, t.noise(2, 14)))
        a = t.per_cell(k) * 6.283
        u, v = bx * np.cos(a) + by * np.sin(a), (by * np.cos(a) - bx * np.sin(a)) * 1.4
        d = np.sqrt(u * u + v * v) + (lump - .5) * size * .7
        dome = np.sqrt(np.clip(1 - (d / np.maximum(r, 1e-5)) ** 2, 0, 1))
        on = ss(0, .25, dome)
        h = h + dome * r * .75
        tone = ramp(t.per_cell(k), (.28, .275, .265), (.43, .42, .395), (.53, .50, .45))
        c = mix(c, tone * (.85 + .3 * grit)[..., None], on)
        rough = mix(rough, .72, on)
    return save(t, 'mud', h, c, rough, cavity=.9)


def slate():
    """Flagstone: split, foot-worn slabs with layered chips. 2 m."""
    t = Tile(2048, 2.0, 41)
    broad, mid, fine = t.noise(1, 7, 1.3), t.noise(5, 80, 1.35), t.noise(60, 800, .8)
    layer = t.warp(broad * .85 + mid * .15, .03) * 5                     # split layers: terraces
    step = np.floor(layer) + ss(.62, .98, layer % 1)
    crack, hair = t.cracks(4, .007, .4), t.cracks(12, .003, .4)
    h = step * .0035 + (mid - .5) * .010 + (fine - .5) * .0026 + t.pits(70, .010, .0006) - crack * .013 - hair * .004
    c = ramp(mid * .6 + broad * .4, (.29, .30, .305), (.40, .405, .405), (.50, .50, .485))
    c *= (.97 + .06 * np.sin(step * 2.4))[..., None]
    c = mix(c, rgb(.35, .315, .25), ss(.56, .78, t.noise(2, 50, 1.1)) * .55)
    c = mix(c, rgb(.24, .265, .22), ss(.58, .92, t.noise(2, 60, 1.2)) * .45)
    c = mix(c, rgb(.12, .115, .105), np.maximum(crack, hair * .7) * .85)
    c *= (.9 + .2 * fine)[..., None]
    return save(t, 'slate', h, c, .70 + .2 * mid, cavity=.5)


def rock():
    """Cliff and boulder rock: fractured, layered, dark. 4 m."""
    t = Tile(2048, 4.0, 51)
    broad = t.noise(1, 8, 1.4)
    fine = t.noise(20, 700, 1.1)
    # Broken faces: small planes tilted every way, sharp where one shears off the next.
    faces = np.zeros((t.n, t.n), 'f4')
    for cells, amp in ((7, .050), (17, .020), (41, .008)):
        e, k, (bx, by) = t.cells(cells, int(cells * 1.6), 1.0, warp=.9 / cells)
        a, tilt = t.per_cell(k) * 6.283, t.per_cell(k)
        faces += amp * tilt * (bx * np.cos(a) + by * np.sin(a)) * cells / t.metres * 1.6
    fract = t.cracks(4, .012, .3, .3)
    rough = t.noise(6, 260, 1.55)
    h = faces + (broad - .5) * .08 + (rough - .5) * .055 + (fine - .5) * .014 - fract * .02
    c = ramp(broad * .4 + fine * .6, (.27, .27, .265), (.38, .375, .36), (.49, .48, .455))
    c = mix(c, rgb(.33, .28, .215), ss(.56, .8, t.noise(2, 40, 1.1)) * .5)
    c = mix(c, rgb(.21, .235, .195), ss(.62, .82, t.noise(3, 70, 1.0)) * .5)
    c = mix(c, rgb(.09, .085, .08), fract * .7)
    return save(t, 'rock', h, c, .80 + .14 * fine, cavity=.35, bump=.8)


def wood():
    """Old weathered planking, grain running up the image (v). 1 m."""
    t = Tile(1024, 1.0, 61)
    # Fibres are noise stretched along v, mirrored about the middle so the tile still wraps.
    y = .5 - abs(t.y - .5)
    def fibre(cx, squash, slope=.8):
        a = t.noise(2, cx, slope)
        return t.sample(a, t.x * t.n + (t.noise(1, 4) - .5) * 70, y * t.n / squash)
    g1, g2, g3 = fibre(60, 14), fibre(220, 26, .5), fibre(480, 40, .3)
    split = ss(.27, .2, g1) * ss(.4, .6, t.noise(1, 6))
    h = (g1 - .5) * .010 + (g2 - .5) * .006 + (g3 - .5) * .005 - split * .012
    c = ramp(g1 * .35 + g2 * .35 + g3 * .3, (.20, .15, .115), (.36, .285, .22), (.50, .42, .34))
    c = mix(c, rgb(.42, .40, .37), ss(.5, .8, t.noise(1, 20, 1.0)) * .55)          # silvered
    c = mix(c, rgb(.09, .07, .055), split * .85)
    c = mix(c, rgb(.17, .13, .10), ss(.6, .8, t.noise(2, 30, 1.0)) * .5)
    return save(t, 'wood', h, c, .78 + .16 * g2, cavity=.9)


def iron():
    """Forged iron gone to rust. 1 m."""
    t = Tile(1024, 1.0, 71)
    broad, fine = t.noise(2, 20, 1.2), t.noise(40, 500, .8)
    rust = ss(.50, .74, t.noise(3, 160, 1.1))
    h = (broad - .5) * .008 + (fine - .5) * .0008 + rust * (.0012 + .003 * (t.noise(60, 500, .6) - .4)) + t.pits(60, .008, .0012)
    c = ramp(fine, (.20, .195, .195), (.34, .335, .33))
    c = mix(c, ramp(t.noise(20, 300, .8), (.15, .095, .07), (.26, .16, .11), (.36, .235, .155)), rust)
    return save(t, 'iron', h, c, .46 + .4 * rust + .1 * fine, metal=.85 * (1 - rust))


def plaster():
    """Old lime render: trowelled, crazed, water-stained. 2 m."""
    t = Tile(1024, 2.0, 81)
    broad, mid, fine = t.noise(1, 8, 1.2), t.noise(5, 60, 1.3), t.noise(60, 480, .7)
    craze = t.cracks(16, .0045, .55, .06)
    lost = ss(.60, .63, t.noise(3, 90, 1.4))
    h = (broad - .5) * .012 + (mid - .5) * .010 + (fine - .5) * .002 - craze * .006 - lost * .008
    c = ramp(mid * .5 + broad * .5, (.42, .41, .38), (.55, .54, .505), (.64, .63, .59))
    c = mix(c, rgb(.44, .39, .32), lost * .6)
    c = mix(c, rgb(.29, .285, .255), ss(.52, .78, t.noise(1, 30, 1.1)) * .6)
    c = mix(c, rgb(.18, .17, .155), craze * .7)
    return save(t, 'plaster', h, c, .88 + .08 * fine)


def clay():
    """Low-fired dark clay, thrown on a wheel: crazed slip, soot, salt bloom. 1 m."""
    t = Tile(1024, 1.0, 101)
    broad, mid, fine = t.noise(1, 7, 1.2), t.noise(5, 70, 1.3), t.noise(60, 480, .8)
    rings = t.blur(np.repeat(t.rng.standard_normal((t.n, 1)).astype('f4'), t.n, 1), .006)     # finger ridges
    rings = rings / rings.std()
    craze = t.cracks(20, .0030, .55, .04)
    lost = ss(.60, .64, t.warp(t.noise(3, 60, 1.3), .02))                                     # slip flaked off
    h = (broad - .5) * .006 + (mid - .5) * .004 + (fine - .5) * .0010 + rings * .0007 - lost * .0016 - craze * .0022 + t.pits(60, .006, .0014)
    c = ramp(mid * .5 + broad * .5, (.215, .165, .135), (.33, .245, .19), (.43, .325, .25))
    c = mix(c, rgb(.47, .345, .255), lost * .7)                                               # raw body under it
    c = mix(c, rgb(.115, .10, .095), ss(.50, .80, t.noise(1, 14, 1.2)) * .75)                 # soot from the kiln
    c = mix(c, rgb(.56, .53, .48), ss(.66, .90, t.noise(3, 90, 1.0)) * .4)                    # salt bloom
    c = mix(c, rgb(.07, .06, .055), craze * .8)
    c *= (.88 + .24 * fine)[..., None]
    return save(t, 'clay', h, c, .62 + .22 * lost + .12 * mid, cavity=.6)


def flesh():
    """Velmora's Comb: brain folds under a damp skin, with veins, pores and strands of gristle. Drawn from three
    sides (kMapFlesh) and tinted by the shell's own colours, so it is nearly grey. 3 m."""
    t = Tile(2048, 3.0, 111)
    broad, mid, fine = t.noise(1, 7, 1.2), t.noise(6, 60, 1.3), t.noise(60, 700, .9)
    def folds(cycles, seed_hi):
        """A labyrinth of ridges `cycles` to the tile, as a brain is folded: noise squeezed into one width again and again."""
        ring = np.exp(-((t.freq - cycles) / (cycles * .30)) ** 2)
        a = t.noise(2, seed_hi) - .5
        for _ in range(4):
            a = np.fft.irfft2(np.fft.rfft2(a) * ring, s=a.shape).astype('f4')
            a = np.tanh(2.2 * a / a.std())
        a = np.fft.irfft2(np.fft.rfft2(a) * np.exp(-(t.freq / (cycles * 5)) ** 2), s=a.shape).astype('f4')
        return np.clip(np.abs(t.warp(a, .035, 6, 40)), 0, 1)
    fold = t.blur(folds(4.6, 12) ** .8, .03)
    lie = ss(.30, .55, t.noise(1, 4, 1.0))                    # folded here, stretched smooth there
    small = t.blur(folds(11, 26) ** .8, .012)
    e, k, _ = t.cells(7, 7, 1.0, warp=.34)
    strand = t.blur(ss(.055, .0, e + (mid - .5) * .07) * ss(.42, .62, t.noise(1, 9)), .010) * (1 - lie * .5)   # gristle
    v, _, _ = t.cells(6, 6, 1.0, warp=.42)
    vein = ss(.013, .002, v + (mid - .5) * .02) * ss(.40, .62, t.noise(1, 8))
    pores = t.pits(70, .010, .004) * ss(.5, .75, t.noise(2, 14))
    h = t.blur((fold - .7) * .070 * (.12 + .88 * lie), .012) + t.blur((small - .7) * .022 * (1 - .7 * lie), .008) + strand * .022 + vein * .007 + \
        (broad - .5) * .03 + (mid - .5) * .012 + (fine - .5) * .0014 + pores
    c = ramp(.42 + .24 * mix(small, fold, lie) + (broad - .5) * 1.0 + (mid - .5) * .35, (.40, .315, .285), (.575, .505, .455), (.70, .64, .58))
    c = mix(c, rgb(.76, .70, .62), strand * .6)
    c = mix(c, rgb(.44, .235, .255), vein * .55)
    c = mix(c, rgb(.55, .52, .36), ss(.60, .88, t.noise(2, 26, 1.2)) * .45)      # bile under the skin
    c = mix(c, rgb(.46, .27, .24), ss(.62, .90, t.noise(3, 50, 1.2)) * .40)      # sore
    c *= (.90 + .20 * fine)[..., None]
    wet = ss(.38, .70, t.noise(1, 22, 1.2))
    return save(t, 'flesh', h, c, .62 - .36 * wet + .10 * strand + .06 * fine, cavity=.13)


ALL = dict(flesh=flesh, limestone=limestone, rubble=rubble, mud=mud, slate=slate, rock=rock, wood=wood, iron=iron, plaster=plaster, clay=clay)


def run(name):
    return ALL[name]()


if __name__ == '__main__':
    names = sys.argv[1:] or list(ALL)
    with ProcessPoolExecutor(8) as pool:
        for done in pool.map(run, names):
            print('wrote', done, flush=True)
