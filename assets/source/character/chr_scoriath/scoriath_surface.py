"""Scoriath's surface: basalt plates split by glowing magma cracks (numpy, object space).

One Voronoi field drives everything, so the geometry and the glow always line up:
  * displacement: plates bulge slightly, cell edges sink into cracks,
  * albedo / roughness / emissive: written as point colour attributes on the high-res mesh,
    then baked onto the game mesh (bake_textures.py).
"""

from __future__ import annotations

import numpy as np

CRACK_WIDTH = 0.012    # m, half-width of a crack's dark/glowing core (v0.13: wider seams)
CRACK_DEPTH = 0.012    # m
PLATE_BULGE = 0.008    # m
BIG_CELL = 0.125       # m, slab size on the big masses (v0.13: slabs, not tiles; was 0.085)
SMALL_CELL = 0.05      # m, slab size on the head, hands, feet and joints (was 0.038)
SEED = 1337

ORANGE = np.array([1.0, 0.33, 0.04])
YELLOW = np.array([1.0, 0.72, 0.22])


def _hash3(cells: np.ndarray, salt: int) -> np.ndarray:
    """Deterministic per-cell random vectors in [0, 1)^3. cells: (..., 3) int64."""
    c = cells.astype(np.uint64)
    h = (c[..., 0] * np.uint64(73856093)) ^ (c[..., 1] * np.uint64(19349663)) ^ (c[..., 2] * np.uint64(83492791))
    h ^= np.uint64(SEED + salt)
    out = []
    for k in range(3):
        x = h + np.uint64(0x9E3779B97F4A7C15 * (k + 1) % (1 << 63))
        x ^= x >> np.uint64(33)
        x *= np.uint64(0xFF51AFD7ED558CCD)
        x ^= x >> np.uint64(33)
        x *= np.uint64(0xC4CEB9FE1A85EC53)
        x ^= x >> np.uint64(33)
        out.append((x >> np.uint64(11)).astype(np.float64) / float(1 << 53))
    return np.stack(out, axis=-1)


def voronoi(p: np.ndarray, cell: float, salt: int = 0, jitter: float = 0.85):
    """F1, F2 distances and the nearest cell id (int64 hash) for points p (N, 3)."""
    q = p / cell
    base = np.floor(q).astype(np.int64)
    f1 = np.full(len(p), np.inf)
    f2 = np.full(len(p), np.inf)
    nearest = np.zeros((len(p), 3), dtype=np.int64)
    for dx in (-1, 0, 1):
        for dy in (-1, 0, 1):
            for dz in (-1, 0, 1):
                c = base + np.array([dx, dy, dz])
                fp = c + 0.5 + (_hash3(c, salt) - 0.5) * jitter
                d = np.linalg.norm(q - fp, axis=1)
                closer = d < f1
                f2 = np.where(closer, f1, np.minimum(f2, d))
                nearest = np.where(closer[:, None], c, nearest)
                f1 = np.where(closer, d, f1)
    return f1 * cell, f2 * cell, nearest


def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def gauss(p: np.ndarray, center, radii) -> np.ndarray:
    d = (p - np.asarray(center)) / np.asarray(radii)
    return np.exp(-np.sum(d * d, axis=1))


def fine_region(p: np.ndarray, j: dict) -> np.ndarray:
    """1 where plates should be small (head, hands, feet, joints), 0 on the big masses."""
    w = np.zeros(len(p))
    w = np.maximum(w, gauss(p, j["head"], (0.14, 0.14, 0.16)))
    for t in ("L", "R"):
        along = j[f"wrist_{t}"] - j[f"elbow_{t}"]
        along = along / np.linalg.norm(along)
        w = np.maximum(w, gauss(p, j[f"wrist_{t}"] + along * 0.12, (0.14, 0.14, 0.14)))
        w = np.maximum(w, gauss(p, j[f"ankle_{t}"] + np.array([0.0, -0.06, -0.06]), (0.13, 0.16, 0.1)))
        w = np.maximum(w, 0.7 * gauss(p, j[f"knee_{t}"], (0.09, 0.09, 0.09)))
        w = np.maximum(w, 0.7 * gauss(p, j[f"elbow_{t}"], (0.08, 0.08, 0.08)))
    return np.clip(w, 0.0, 1.0)


def heat_map(p: np.ndarray, n: np.ndarray, j: dict) -> np.ndarray:
    """How hot the cracks run: sternum, abdomen, inner limbs and joints burn; the back smoulders."""
    front = np.clip(-n[:, 1], 0.0, 1.0)
    h = 0.1 + 0.3 * front
    h += 0.3 * gauss(p, (0.0, 0.0, 1.62), (0.45, 0.3, 0.3))            # v0.13: the whole upper body runs hot
    h += 0.65 * gauss(p, (0.0, -0.1, 1.62), (0.07, 0.2, 0.22))         # sternum line
    h += 0.45 * gauss(p, (0.0, -0.1, 1.38), (0.12, 0.2, 0.14))         # abdomen
    h += 0.35 * gauss(p, (0.0, -0.1, 1.75), (0.22, 0.2, 0.08))         # under the collarbones
    back = np.clip(n[:, 1], 0.0, 1.0)
    for t in ("L", "R"):
        side = 1.0 if t == "L" else -1.0
        inward = np.clip(-side * n[:, 0], 0.0, 1.0)
        arm = gauss(p, (j[f"shoulder_{t}"] + j[f"elbow_{t}"]) * 0.5, (0.3, 0.2, 0.3))
        h += 0.3 * arm * (0.4 + inward)
        # v0.13: the forearms and knuckles are the hottest seams after the sternum.
        h += 0.7 * gauss(p, (j[f"elbow_{t}"] + j[f"wrist_{t}"]) * 0.5, (0.2, 0.2, 0.2))
        h += 0.6 * gauss(p, j[f"wrist_{t}"] + (j[f"wrist_{t}"] - j[f"elbow_{t}"]) * 0.35, (0.12, 0.12, 0.12))
        h += 0.45 * gauss(p, j[f"elbow_{t}"], (0.09, 0.09, 0.09))
        h += 0.4 * gauss(p, j[f"knee_{t}"], (0.1, 0.1, 0.1))
        h += 0.15 * gauss(p, (j[f"hip_{t}"] + j[f"knee_{t}"]) * 0.5, (0.15, 0.15, 0.25)) * front
        h += 0.2 * gauss(p, (j[f"knee_{t}"] + j[f"ankle_{t}"]) * 0.5, (0.1, 0.12, 0.25)) * front
        # The X across the shoulder blades (back view of the reference).
        for f in np.linspace(0.0, 1.0, 6):
            c = np.array([side * (0.32 - 0.3 * f), 0.15, 1.82 - 0.36 * f])
            h += 0.4 * gauss(p, c, (0.06, 0.25, 0.06)) * back
    # Low-frequency variation: some seams run hot, neighbours have gone dark.
    x, y, z = p[:, 0], p[:, 1], p[:, 2]
    wobble = np.sin(9.1 * x + 1.3) * np.sin(7.3 * y + 0.7) * np.sin(8.7 * z + 2.1)
    wobble += 0.5 * np.sin(17.0 * x - 2.0) * np.sin(13.0 * z + 0.4)
    h = h * 0.85 + 0.3 * wobble
    return np.clip(h, 0.0, 1.0)


def plate_surface(co: np.ndarray, no: np.ndarray, j: dict, fine_override=None):
    """`j`: joint name -> np.array. Returns (displaced positions, crack mask 0..1, crack core 0..1, cell random 0..1)."""
    fine = fine_region(co, j) if fine_override is None else fine_override
    big = voronoi(co, BIG_CELL, salt=1)
    small = voronoi(co, SMALL_CELL, salt=2)
    edge = (big[1] - big[0]) * (1.0 - fine) + (small[1] - small[0]) * fine
    rnd = _hash3(big[2], 7)[:, 0] * (1.0 - fine) + _hash3(small[2], 8)[:, 0] * fine

    # Faceted plates: each cell is a slightly tilted slab (random slope), not a cushion.
    def slab(v, cell, salt):
        centre = (v[2] + 0.5 + (_hash3(v[2], 0) - 0.5) * 0.85) * cell
        tilt = (_hash3(v[2], salt) - 0.5) * 2.0
        return np.clip(np.sum((co - centre) * tilt, axis=1) * 0.22, -0.014, 0.014)

    facet = slab(big, BIG_CELL, 11) * (1.0 - fine) + slab(small, SMALL_CELL, 12) * fine

    crack = 1.0 - smoothstep(0.0, CRACK_WIDTH, edge)
    core = 1.0 - smoothstep(0.0, CRACK_WIDTH * 0.45, edge)
    cell_r = BIG_CELL * (1.0 - fine) + SMALL_CELL * fine
    rim = np.clip(edge / (cell_r * 0.12), 0.0, 1.0)  # bevel into the crack
    disp = (PLATE_BULGE * (0.4 + 0.9 * rnd) + facet) * rim - CRACK_DEPTH * crack
    return co + no * disp[:, None], crack, core, rnd


def colours(crack: np.ndarray, core: np.ndarray, rnd: np.ndarray, heat: np.ndarray, cavity: np.ndarray):
    """Albedo (linear), emissive (linear HDR / 8, stored 0..1), roughness."""
    n = len(crack)
    basalt = 0.05 + 0.04 * rnd[:, None] * np.array([1.0, 0.96, 0.92])
    basalt = basalt * np.array([1.0, 0.93, 0.88])                       # faintly warm charcoal
    basalt *= (1.0 - 0.45 * cavity)[:, None]
    ash = np.array([0.09, 0.085, 0.08])
    dust = np.clip(cavity * 0.6 - crack, 0.0, 1.0)[:, None]
    albedo = basalt * (1.0 - dust) + ash * dust * 0.6
    glow = crack * smoothstep(0.28, 0.72, heat)  # cool zones keep dark, dead cracks
    crack_col = ORANGE * 0.25 * smoothstep(0.0, 0.3, glow)[:, None] + 0.012 * (1.0 - smoothstep(0.0, 0.3, glow))[:, None]
    albedo = albedo * (1.0 - crack[:, None]) + crack_col * crack[:, None]

    temp = np.clip(core * heat * 1.2, 0.0, 1.0)[:, None]
    emis = (ORANGE * (1.0 - temp) + YELLOW * temp) * glow[:, None]

    rough = 0.84 - 0.1 * rnd - 0.3 * crack  # matte basalt plates, glassy obsidian crack edges
    return albedo, emis, np.clip(rough, 0.3, 0.95)
