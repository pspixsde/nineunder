"""Last step: writes the Warden and his mirrored twin.

  assets/models/character/chr_warden.glb         axe in the right hand, lantern in the left
  assets/models/character/chr_warden_twin.glb    the same man in a mirror
  clips.json                                     what the game needs to know about the clips
"""
import json
import struct

import numpy as np

import clips
import rig
import solver
from build_body import OUT
from gear import GLASS

MODELS = clips.HERE.parents[2] / "models" / "character"
GLOW = 1.8
SHEETS = ("plate", "gear", "mail")


class Glb:
    def __init__(self):
        self.bin, self.views, self.acc = bytearray(), [], []

    def view(self, raw, target=None):
        while len(self.bin) % 4:
            self.bin.append(0)
        v = {"buffer": 0, "byteOffset": len(self.bin), "byteLength": len(raw)}
        if target:
            v["target"] = target
        self.bin += raw
        self.views.append(v)
        return len(self.views) - 1

    def add(self, a, kind, ctype, target=None, bounds=False, unit=False):
        dt = {5126: "<f4", 5123: "<u2", 5125: "<u4", 5121: "u1"}[ctype]
        a = np.ascontiguousarray(a, dt)
        d = {"bufferView": self.view(a.tobytes(), target), "componentType": ctype, "count": len(a), "type": kind}
        if unit:
            d["normalized"] = True
        if bounds:
            f = a.reshape(len(a), -1)
            d["min"], d["max"] = [float(x) for x in f.min(0)], [float(x) for x in f.max(0)]
        self.acc.append(d)
        return len(self.acc) - 1


def bytes_of_weights(W):
    """Weights as bytes that still add up to 255."""
    w = np.floor(W * 255)
    left = (255 - w.sum(1)).astype(int)
    order = np.argsort(-(W * 255 - w), axis=1)
    for k in range(4):
        w[np.arange(len(w)), order[:, k]] += k < left
    return w


def mirrored_name(n):
    return n[:-1] + {"l": "r", "r": "l"}[n[-1]] if n.endswith(("_l", "_r")) else n


def write(path, m, motion, twin):
    X = np.array([-1.0, 1, 1]) if twin else np.ones(3)
    name = "WardenTwin" if twin else "Warden"
    g, J = Glb(), len(rig.NAMES)
    prims = []
    glass = m["kind"] == GLASS
    for k in range(4):                                       # the last is the glass of the lantern: the game dims and feeds it (EnemyAnimator::tint)
        tri = m["I"][glass if k == 3 else (m["sheet"] == k) & ~glass]
        use, idx = np.unique(tri, return_inverse=True)
        idx = idx.reshape(-1, 3)[:, ::-1 if twin else 1]
        prims.append({"attributes": {
            "POSITION": g.add(m["P"][use] * X, "VEC3", 5126, 34962, True),
            "NORMAL": g.add(m["N"][use] * X, "VEC3", 5126, 34962),
            "TANGENT": g.add(m["T"][use] * [*X, X[0]], "VEC4", 5126, 34962),
            "TEXCOORD_0": g.add(m["UV"][use], "VEC2", 5126, 34962),
            "COLOR_0": g.add(np.round(np.clip(m["C"][use], 0, 1) * 255), "VEC4", 5121, 34962, unit=True),
            "JOINTS_0": g.add(m["J"][use], "VEC4", 5121, 34962),
            "WEIGHTS_0": g.add(bytes_of_weights(m["W"][use]), "VEC4", 5121, 34962, unit=True)},
            "indices": g.add(idx.reshape(-1), "SCALAR", 5125, 34963), "material": k})
    ibm = np.tile(np.eye(4), (J, 1, 1))
    ibm[:, 3, :3] = -rig.REST * X                            # column-major
    ib = g.add(ibm.reshape(J, 16), "MAT4", 5126)

    names = [mirrored_name(n) if twin else n for n in rig.NAMES]
    nodes = []
    for i, n in enumerate(names):
        d = {"name": n, "translation": [float(x) for x in rig.OFFSET[i] * X]}
        kids = [k for k, p in enumerate(rig.PARENT) if p == i]
        if kids:
            d["children"] = kids
        nodes.append(d)
    nodes.append({"name": name, "mesh": 0, "skin": 0})

    anims, pel = [], rig.INDEX["pelvis"]
    for clip, (q, t) in motion.items():
        n = len(q)
        time, one = g.add(np.arange(n) / clips.FPS, "SCALAR", 5126, None, True), g.add(np.array([0.0]), "SCALAR", 5126, None, True)
        samplers, channels = [], []

        def track(node, path, v, kind):
            still = np.abs(v - v[0]).max() < 1e-5
            samplers.append({"input": one if still else time, "interpolation": "LINEAR", "output": g.add(v[:1] if still else v, kind, 5126)})
            channels.append({"sampler": len(samplers) - 1, "target": {"node": node, "path": path}})
        for i in range(J):
            track(i, "rotation", q[:, i] * ([1, -1, -1, 1] if twin else 1), "VEC4")
        track(pel, "translation", t[:, pel] * X, "VEC3")
        anims.append({"name": clip, "samplers": samplers, "channels": channels})

    maps = [(s, k) for s in SHEETS for k in ("albedo", "normal", "orm")] + [("gear", "emissive")]
    images = [{"name": f"warden_{s}_{k}", "mimeType": "image/jpeg", "bufferView": g.view((OUT / f"{s}_{k}.jpg").read_bytes())} for s, k in maps]
    mats = [{"name": f"warden_{s}", "pbrMetallicRoughness": {"baseColorTexture": {"index": 3 * i}, "metallicRoughnessTexture": {"index": 3 * i + 2}, "metallicFactor": 1.0, "roughnessFactor": 1.0},
             "normalTexture": {"index": 3 * i + 1}, "occlusionTexture": {"index": 3 * i + 2}} for i, s in enumerate(SHEETS)]
    mats.append({**mats[1], "name": "warden_glass"})
    for lit in (mats[1], mats[3]):
        lit.update({"emissiveTexture": {"index": 9}, "emissiveFactor": [1, 1, 1], "extensions": {"KHR_materials_emissive_strength": {"emissiveStrength": GLOW}}})
    doc = {
        "asset": {"version": "2.0", "generator": "Nine Under chr_warden/export.py"}, "extensionsUsed": ["KHR_materials_emissive_strength"],
        "scene": 0, "scenes": [{"nodes": [0, J]}], "nodes": nodes, "meshes": [{"name": name, "primitives": prims}],
        "skins": [{"name": name, "joints": list(range(J)), "inverseBindMatrices": ib, "skeleton": 0}], "materials": mats,
        "textures": [{"source": k, "sampler": 0} for k in range(len(images))], "samplers": [{"magFilter": 9729, "minFilter": 9987, "wrapS": 10497, "wrapT": 10497}],
        "images": images, "animations": anims, "accessors": g.acc, "bufferViews": g.views, "buffers": [{"byteLength": 0}],
    }
    while len(g.bin) % 4:
        g.bin.append(0)
    doc["buffers"][0]["byteLength"] = len(g.bin)
    js = json.dumps(doc, separators=(",", ":")).encode()
    js += b" " * (-len(js) % 4)
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(g.bin)))
        f.write(struct.pack("<II", len(js), 0x4E4F534A) + js)
        f.write(struct.pack("<II", len(g.bin), 0x004E4942) + bytes(g.bin))
    print(path.name, path.stat().st_size // 1024, "KB")


def main():
    assert rig.PARENT[0] < 0 and all(p >= 0 for p in rig.PARENT[1:])
    m = np.load(OUT / "mesh.npz")
    m = {k: m[k] for k in m}
    motion = {n: solver.local(*clips.solved(n)) for n in clips.CLIPS}
    write(MODELS / "chr_warden.glb", m, motion, False)
    write(MODELS / "chr_warden_twin.glb", m, motion, True)
    (clips.HERE / "clips.json").write_text(json.dumps({
        "fps": clips.FPS, "walk_speed": clips.WALK_SPEED, "run_speed": clips.RUN_SPEED, "turn_degrees_per_second": round(clips.TURN_DEG / clips.TURN_DUR, 1),
        "joints": len(rig.NAMES), "triangles": len(m["I"]), "guard_speed": clips.GUARD_SPEED, "loops": sorted(clips.LOOPS), "events": clips.EVENTS,
        "travel": {k: {"metres": v[0], "from": v[1], "to": v[2]} for k, v in clips.GO.items()},
        "clips": {k: round((len(q) - 1) / clips.FPS, 3) for k, (q, _) in motion.items()}}, indent=1) + "\n")


if __name__ == "__main__":
    main()
