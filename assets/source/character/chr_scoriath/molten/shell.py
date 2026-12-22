"""Scoriath's body as one closed surface: the sculpt without its head, horns, clothes and loose drips.

The sculpt's skin is open in many places (behind the shoulders, under the clothes, between the plates).
Its solid inside and its walls become one distance field, thin scraps are worn away, and the surface is
meshed again and pulled back onto the sculpt so its carving stays.
"""
import numpy as np
from scipy import ndimage
from scipy.spatial import cKDTree
from skimage.measure import marching_cubes

import head

WALL = 0.0016     # half a wall's thickness
OLD_RADIUS = np.array([.034, .034, .034, .035, .037, .038, .038])
SCRAP = 0.0058    # anything thinner than twice this is a scrap


def biggest(mask):
    lab, _ = ndimage.label(mask)
    return lab == np.bincount(lab.ravel())[1:].argmax() + 1


def build(P, C, I, solid, lo, cell, cloth):
    """`cloth`: which faces belong to the clothes. Returns points, colours and faces of the closed body, and its volume."""
    dim = np.array(solid.shape)
    mid = P[I].mean(1)
    horn = np.stack([np.abs(mid[:, 0]), mid[:, 1], mid[:, 2]], 1)
    horn = head.segment_distance(horn, head.OLD_HORN, OLD_RADIUS) < 0
    belt = (mid[:, 1] < .088) & (mid[:, 1] > -.10) & (np.abs(mid[:, 0]) < .158)  # what is left of it, and drips
    drip = (np.abs(mid[:, 0]) > .165) & (np.abs(mid[:, 0]) < .245) & (mid[:, 1] > -.005) & (mid[:, 1] < .125) & (mid[:, 2] > .028)
    keep = ~cloth & ~belt & ~drip & ~horn & ~((mid[:, 1] > head.neck(mid[:, 2])) & (np.abs(mid[:, 0]) < .10))
    skin = head.surface_points(P, I[keep], .0015)
    tree = cKDTree(skin)

    d = (ndimage.distance_transform_edt(~solid) - ndimage.distance_transform_edt(solid)).astype("f4") * cell
    near = np.argwhere(np.abs(d) < .010)
    q = lo + (near + .5) * cell
    w, _ = tree.query(q, distance_upper_bound=.008, workers=-1)
    e = np.minimum(d[tuple(near.T)], np.minimum(w, .008) - WALL)
    m = np.stack([np.abs(q[:, 0]), q[:, 1], q[:, 2]], 1)
    e = np.maximum(e, -head.segment_distance(m, head.OLD_HORN, OLD_RADIUS))
    d[tuple(near.T)] = e
    gx, gy, gz = np.meshgrid(*(lo[k] + (np.arange(dim[k]) + .5) * cell for k in range(3)), indexing="ij", sparse=True)
    ax = np.abs(gx)
    d = np.where(ax < .10, np.maximum(d, gy - head.neck(gz)), d)
    # his waist is smooth under the belt
    soft = ndimage.gaussian_filter(d, 3.5)
    t = np.clip(np.minimum(np.minimum(.092 - gy, gy + .085), .165 - ax) / .012, 0, 1)
    d = d * (1 - t) + soft * t
    # his arms are fused to his ribs in the sculpt: part them, so each side has a skin of its own
    slot = np.maximum(np.maximum(np.abs(ax - .147) - .0050, gy - .228), .08 - gy)
    d = np.maximum(d, -slot)
    full = ndimage.binary_fill_holes(biggest(d < 0))

    # wear scraps away, but not the claws and toes
    r = np.where((ax > .185) & (gy < -.02) | (gy < -.40), .0022, SCRAP)
    core = ndimage.distance_transform_edt(full) * cell > r
    worn = biggest(full & (ndimage.distance_transform_edt(~core) * cell < r + .0022))
    d = ndimage.distance_transform_edt(~worn) - ndimage.distance_transform_edt(worn)
    d = ndimage.gaussian_filter(d.astype("f4"), 1.0)
    v, f, _, _ = marching_cubes(d, 0.0)
    v, f = lo + (v + .5) * cell, f.astype(np.int64)
    a, b, c = v[f[:, 0]], v[f[:, 1]], v[f[:, 2]]
    if (np.cross(a, b) * c).sum() < 0:
        f = f[:, ::-1]
    # back onto the carving, evenly
    e = np.concatenate([f[:, :2], f[:, 1:], f[:, [2, 0]]])
    deg = np.bincount(e[:, 0], minlength=len(v))[:, None]
    dist, k = tree.query(v, distance_upper_bound=.0055, workers=-1)
    hit = np.isfinite(dist)
    move = np.zeros_like(v)
    move[hit] = skin[k[hit]] - v[hit]
    for _ in range(2):
        s = np.stack([np.bincount(e[:, 0], move[e[:, 1], i], len(v)) for i in range(3)], 1) / deg
        move = .5 * move + .5 * s
    v = v + move
    col = cKDTree(P).query(v, k=3, workers=-1)[1]
    return v, C[col].mean(1), f, worn
