"""Scoriath's hard parts: ram horns, crest, rock shards, claws, teeth, lava drips.

Every part is rigid: its vertices carry one joint key (see JOINT_KEYS) that build_model.py maps
to a bone. Parts are separate shells pushed into the body surface (found by ray casts), so
they never need to be fused into the remeshed body.
"""

from __future__ import annotations

import math
import random

import bmesh
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

import scoriath_body as body

# Part kinds (material behaviour in the bake).
HORN, SHARD, CLAW, TOOTH, DRIP = 0, 1, 2, 3, 4


class Parts:
    """Collects part geometry plus per-vertex joint key, kind and 0..1 'from base' value."""

    def __init__(self, bvh: BVHTree, seed: int = 7) -> None:
        self.bm = bmesh.new()
        self.bvh = bvh
        self.rng = random.Random(seed)
        self.vert_info: dict[int, tuple[str, int, float]] = {}

    # -- helpers ------------------------------------------------------------------------------
    def _tag(self, verts, joint: str, kind: int, base: Vector, tip: Vector) -> None:
        axis = tip - base
        length2 = max(axis.length_squared, 1e-9)
        for v in verts:
            t = max(0.0, min(1.0, (v.co - base).dot(axis) / length2))
            self.vert_info[id(v)] = (joint, kind, t)

    def surface(self, inside: Vector, direction: Vector, bury: float = 0.025) -> Vector:
        """Point on the body surface hit from outside along -direction, pushed `bury` inside."""
        d = direction.normalized()
        origin = inside + d * 0.6
        hit, _normal, _idx, _dist = self.bvh.ray_cast(origin, -d, 1.0)
        if hit is None:
            return inside
        return hit - d * bury

    # -- primitives ---------------------------------------------------------------------------
    def shard(self, joint: str, base: Vector, tip: Vector, radius: float, sides: int = 5,
              kind: int = SHARD) -> None:
        """A jagged rock shard: irregular cone with a broken mid ring."""
        rng = self.rng
        axis = tip - base
        q = axis.normalized().to_track_quat("Z", "Y")
        rot = q.to_matrix().to_4x4() @ Matrix.Rotation(rng.uniform(0, 2 * math.pi), 4, "Z")
        rings = [(0.0, 1.0), (0.45, rng.uniform(0.55, 0.75)), (0.8, rng.uniform(0.2, 0.35))]
        ring_verts = []
        for h, scale in rings:
            ring = []
            for k in range(sides):
                a = 2 * math.pi * k / sides + rng.uniform(-0.25, 0.25)
                r = radius * scale * rng.uniform(0.75, 1.15)
                local = Vector((math.cos(a) * r, math.sin(a) * r * rng.uniform(0.55, 0.9), 0.0))
                p = base + (rot @ local.to_4d()).to_3d() + axis * (h + rng.uniform(-0.04, 0.04))
                ring.append(self.bm.verts.new(p))
            ring_verts.append(ring)
        apex = self.bm.verts.new(tip)
        bottom = self.bm.verts.new(base - axis.normalized() * radius * 0.3)
        for r0, r1 in zip(ring_verts, ring_verts[1:]):
            for k in range(sides):
                self.bm.faces.new((r0[k], r0[(k + 1) % sides], r1[(k + 1) % sides], r1[k]))
        top = ring_verts[-1]
        for k in range(sides):
            self.bm.faces.new((top[k], top[(k + 1) % sides], apex))
            self.bm.faces.new((ring_verts[0][(k + 1) % sides], ring_verts[0][k], bottom))
        self._tag([v for ring in ring_verts for v in ring] + [apex, bottom], joint, kind, base, tip)

    def tube(self, joint: str, centres: list[Vector], radii: list[float], sides: int, kind: int) -> None:
        """Closed tube along a centre line (horns)."""
        rings = []
        prev_n = None
        for i, c in enumerate(centres):
            t = centres[min(i + 1, len(centres) - 1)] - centres[max(i - 1, 0)]
            t.normalize()
            n = (prev_n - t * prev_n.dot(t)).normalized() if prev_n else t.orthogonal().normalized()
            prev_n = n
            b = t.cross(n)
            ring = [self.bm.verts.new(c + (n * math.cos(2 * math.pi * k / sides) + b * math.sin(2 * math.pi * k / sides))
                                      * radii[i]) for k in range(sides)]
            rings.append(ring)
        for r0, r1 in zip(rings, rings[1:]):
            for k in range(sides):
                self.bm.faces.new((r0[k], r0[(k + 1) % sides], r1[(k + 1) % sides], r1[k]))
        self.bm.faces.new(list(reversed(rings[0])))
        tip = self.bm.verts.new(centres[-1] + (centres[-1] - centres[-2]).normalized() * radii[-1] * 2.0)
        for k in range(sides):
            self.bm.faces.new((rings[-1][k], rings[-1][(k + 1) % sides], tip))
        self._tag([v for r in rings for v in r] + [tip], joint, kind, centres[0], centres[-1])


# ---------------------------------------------------------------------------------------------


def build_horns(p: Parts, j: dict[str, Vector]) -> None:
    """Ram horns: up from the temples, out, down past the ears, tips curling forward."""
    h = j["head"]
    k = body.HEAD_SCALE
    for s in (1.0, -1.0):
        root = h + Vector((s * 0.065, 0.01, 0.11)) * k
        centre = h + Vector((s * 0.165, 0.0, 0.095)) * k
        rel = root - centre
        phi0 = math.atan2(rel.z, s * rel.x)
        rho0 = rel.length
        pts, radii = [], []
        n = 56
        for i in range(n):
            t = i / (n - 1)
            phi = phi0 - t * 1.85 * math.pi
            rho = rho0 * (1.0 - 0.5 * t)
            u = math.cos(phi) * rho + 0.05 * t * k
            pts.append(centre + Vector((s * u, -0.11 * t * t * k, math.sin(phi) * rho)))
            ridge = 1.0 + 0.07 * math.sin(t * 46.0)
            radii.append((0.052 * (1.0 - t) ** 0.8 + 0.006) * ridge * k)
        p.tube("head", pts, radii, 12, HORN)


def build_crest(p: Parts, j: dict[str, Vector]) -> None:
    h = j["head"]
    hs = body.HEAD_SCALE
    for k in range(5):
        t = k / 4
        inside = h + Vector((0.0, -0.06 + 0.13 * t, 0.12 - 0.02 * t)) * hs
        d = Vector((0.0, -0.2 + 0.9 * t, 1.0))
        base = p.surface(inside, d, 0.012)
        p.shard("head", base, base + d.normalized() * (0.045 - 0.012 * abs(t - 0.4)), 0.016, 4)
    for s in (1.0, -1.0):  # jaw and cheek spurs
        for k, (off, d) in enumerate(((Vector((0.08, -0.03, -0.04)), Vector((1.0, 0.2, -0.6))),
                                      (Vector((0.075, -0.06, 0.0)), Vector((1.0, -0.2, 0.1))))):
            inside = h + body.mirror(off, s) * 0.7 * hs
            dd = body.mirror(d, s)
            base = p.surface(inside, dd, 0.01)
            p.shard("head", base, base + dd.normalized() * 0.035, 0.013, 4)


def build_teeth(p: Parts, j: dict[str, Vector]) -> None:
    h = j["head"]
    hs = body.HEAD_SCALE
    mouth_z = h.z - 0.028 * hs
    for k in range(9):
        x = (-0.044 + 0.011 * k) * hs
        inside = Vector((x, h.y - 0.05 * hs, mouth_z))
        front = p.surface(inside, Vector((0.0, -1.0, 0.0)), 0.006)
        long = (0.022 if k in (1, 7) else 0.014) * hs
        p.shard("head", front + Vector((0, 0, 0.006)), front + Vector((0, -0.004, -long)), 0.0055, 4, TOOTH)
        p.shard("head", front - Vector((0, 0, 0.006)), front + Vector((0, -0.004, long * 0.8)), 0.005, 4, TOOTH)


def build_claws(p: Parts, claws: list) -> None:
    """Claws from scoriath_body (hand fingers then thumb, per side; then feet)."""
    for joint, base, tip, r in claws:
        p.shard(joint, base, tip, r, 6, CLAW)


def build_shards(p: Parts, j: dict[str, Vector]) -> None:
    """After the v0.13 reference: big spikes on the shoulders, crystalline blades along the outer
    forearms, an elbow spur, knee and shin plates with spikes, and a ridge down the spine."""
    rng = p.rng
    for s, t in ((1.0, "L"), (-1.0, "R")):
        # Shoulder: a few big spikes rising up and out, plus small ones round them.
        sh = j[f"shoulder_{t}"]
        for k in range(7):
            big = k < 3
            d = Vector((s * rng.uniform(0.35, 0.9), rng.uniform(-0.2, 0.5), rng.uniform(0.7, 1.0)))
            base = p.surface(sh + Vector((s * 0.03, 0.0, 0.02)), d, 0.035)
            length = rng.uniform(0.24, 0.34) if big else rng.uniform(0.1, 0.16)
            tip = base + (d.normalized() + Vector((0, 0, 0.35))).normalized() * length
            p.shard(f"upperarm_{t}", base, tip, rng.uniform(0.065, 0.085) if big else rng.uniform(0.035, 0.05))
        # Forearm blades along the outer edge, leaning back toward the elbow.
        el, wr = j[f"elbow_{t}"], j[f"wrist_{t}"]
        _w, d_arm, n_palm, _ = body.hand_frame(j, t)
        out = (-n_palm + Vector((0.0, 0.45, 0.0))).normalized()
        for k in range(5):
            c = el.lerp(wr, 0.1 + 0.17 * k)
            base = p.surface(c, out, 0.03)
            tip = base + (out * 0.85 - d_arm * 0.6).normalized() * rng.uniform(0.13, 0.22)
            p.shard(f"forearm_{t}", base, tip, rng.uniform(0.038, 0.05))
        base = p.surface(el, Vector((0.0, 1.0, 0.2)), 0.03)
        p.shard(f"upperarm_{t}", base, base + Vector((s * 0.03, 0.17, -0.04)), 0.045)  # elbow spur
        # Outer thigh: two short shards. Knee: a plate spike. Shin and calf: spikes.
        hip, kn, an = j[f"hip_{t}"], j[f"knee_{t}"], j[f"ankle_{t}"]
        for k in range(2):
            c = hip.lerp(kn, 0.4 + 0.25 * k)
            d = Vector((s * 1.0, -0.2, 0.15))
            base = p.surface(c, d)
            p.shard(f"thigh_{t}", base, base + (d.normalized() + Vector((0, 0, 0.9))).normalized()
                    * rng.uniform(0.07, 0.1), rng.uniform(0.028, 0.035))
        knee_base = p.surface(kn, Vector((0.0, -1.0, 0.1)), 0.03)
        p.shard(f"shin_{t}", knee_base, knee_base + Vector((0.0, -0.12, 0.11)), 0.055)
        for k in range(3):
            c = kn.lerp(an, 0.25 + 0.2 * k)
            d = Vector((s * 0.8, 0.5, 0.0))  # calf side, pointing back and up
            base = p.surface(c, d)
            p.shard(f"shin_{t}", base, base + (d.normalized() + Vector((0, 0, 1.2))).normalized()
                    * rng.uniform(0.1, 0.16), rng.uniform(0.035, 0.048))
    # Spine ridge, from the waist to the base of the skull, biggest between the shoulder blades.
    for k in range(8):
        z = 1.3 + 0.075 * k
        inside = Vector((0.0, 0.08, z))
        d = Vector((rng.uniform(-0.12, 0.12), 1.0, 0.5))
        base = p.surface(inside, d, 0.03)
        joint = "spine" if z < 1.45 else "chest"
        size = 1.0 - abs(z - 1.62) * 1.6
        p.shard(joint, base, base + d.normalized() * rng.uniform(0.1, 0.13) * (0.7 + 0.8 * size),
                rng.uniform(0.03, 0.04) * (0.8 + 0.5 * size))


def build_drips(p: Parts, j: dict[str, Vector]) -> None:
    """Lava hanging from the underside of each forearm: a glowing bead on a thin neck (rigid,
    weighted to the forearm, so it swings with the arm)."""
    rng = p.rng
    for t in ("L", "R"):
        el, wr = j[f"elbow_{t}"], j[f"wrist_{t}"]
        _w, _d, n_palm, _ = body.hand_frame(j, t)
        under = (n_palm + Vector((0.0, 0.0, -0.6))).normalized()
        for k, f in enumerate((0.55, 0.78)):
            root = p.surface(el.lerp(wr, f) + Vector((0.0, (k - 0.5) * 0.05, 0.0)), under, 0.02)
            length = rng.uniform(0.05, 0.08)
            tip = root + Vector((0.0, 0.0, -length))
            p.shard(f"forearm_{t}", root, tip, 0.012, 5, DRIP)
            bead = tip + Vector((0.0, 0.0, 0.006))
            p.shard(f"forearm_{t}", bead + Vector((0.0, 0.0, 0.012)), bead - Vector((0.0, 0.0, 0.014)), 0.011, 6, DRIP)
