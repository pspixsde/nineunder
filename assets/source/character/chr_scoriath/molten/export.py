"""Step 4: solve every clip and write assets/models/character/chr_scoriath.glb and clips.json.

`export.py walk` writes only that clip, on the bare skeleton, to chr_scoriath_walk.glb: the game reads a clip from
there when the model itself lacks it, so a new clip does not cost another copy of the model in git.
`export.py moves` does the same for all of moves.py, in one file.
"""
import json
import struct
import sys
from pathlib import Path

import numpy as np

import clips
import moves
import rig
import solver

HERE = Path(__file__).parent
REPO = HERE.parents[4]
BUILD = REPO / "build" / "scoriath"
OUT = REPO / "assets" / "models" / "character" / "chr_scoriath.glb"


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

    def add(self, a, kind, ctype, target=None, bounds=False):
        dt = {5126: "<f4", 5123: "<u2", 5125: "<u4", 5121: "u1"}[ctype]
        a = np.ascontiguousarray(a, dt)
        d = {"bufferView": self.view(a.tobytes(), target), "componentType": ctype, "count": len(a), "type": kind}
        if bounds:
            f = a.reshape(len(a), -1)
            d["min"], d["max"] = [float(x) for x in f.min(0)], [float(x) for x in f.max(0)]
        self.acc.append(d)
        return len(self.acc) - 1


def skeleton(g):
    """Joint nodes and the accessor of their inverse bind matrices."""
    J = len(rig.NAMES)
    ibm = np.tile(np.eye(4), (J, 1, 1))
    ibm[:, 3, :3] = -rig.REST  # column-major
    ib = g.add(ibm.reshape(J, 16), "MAT4", 5126)
    nodes = []
    for i, n in enumerate(rig.NAMES):
        d = {"name": n, "translation": [float(x) for x in rig.OFFSET[i]]}
        kids = [k for k, p in enumerate(rig.PARENT) if p == i]
        if kids:
            d["children"] = kids
        nodes.append(d)
    return nodes, ib


def animations(g, names):
    anims, meta = [], {}
    for name in names:
        ch, n = {**clips.CLIPS, **moves.CLIPS}[name]()
        q, t, _, _ = solver.solve(ch, n)
        time = g.add(np.arange(n) / clips.FPS, "SCALAR", 5126, None, True)
        one = g.add(np.array([0.0]), "SCALAR", 5126, None, True)
        samplers, channels = [], []

        def track(node, path, v, kind):
            still = np.abs(v - v[0]).max() < 1e-5
            samplers.append({"input": one if still else time, "interpolation": "LINEAR",
                             "output": g.add(v[:1] if still else v, kind, 5126)})
            channels.append({"sampler": len(samplers) - 1, "target": {"node": node, "path": path}})
        for i in range(len(rig.NAMES)):
            if not rig.NAMES[i].startswith("skirt"):  # the game moves the cloth
                track(i, "rotation", q[:, i], "VEC4")
        track(rig.INDEX["pelvis"], "translation", t[:, rig.INDEX["pelvis"]], "VEC3")
        anims.append({"name": name, "samplers": samplers, "channels": channels})
        meta[name] = round((n - 1) / clips.FPS, 3)
    return anims, meta


def write(path, doc, g):
    while len(g.bin) % 4:
        g.bin.append(0)
    doc["buffers"][0]["byteLength"] = len(g.bin)
    js = json.dumps(doc, separators=(",", ":")).encode()
    js += b" " * (-len(js) % 4)
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(g.bin)))
        f.write(struct.pack("<II", len(js), 0x4E4F534A) + js)
        f.write(struct.pack("<II", len(g.bin), 0x004E4942) + bytes(g.bin))


def clip_file(name, clip_names):
    g = Glb()
    nodes, ib = skeleton(g)
    anims, meta = animations(g, clip_names)
    out = OUT.with_name(f"{OUT.stem}_{name}.glb")
    write(out, {
        "asset": {"version": "2.0", "generator": "Nine Under molten/export.py"},
        "scene": 0, "scenes": [{"nodes": [0]}], "nodes": nodes,
        "skins": [{"name": "Scoriath", "joints": list(range(len(nodes))), "inverseBindMatrices": ib, "skeleton": 0}],
        "animations": anims, "accessors": g.acc, "bufferViews": g.views, "buffers": [{"byteLength": 0}]}, g)
    print(out.name, out.stat().st_size // 1024, "KB", meta)


def main():
    g = Glb()
    m = np.load(BUILD / "mesh.npz")
    J = len(rig.NAMES)
    attr = {
        "POSITION": g.add(m["P"], "VEC3", 5126, 34962, True),
        "NORMAL": g.add(m["N"], "VEC3", 5126, 34962),
        "TANGENT": g.add(m["T"], "VEC4", 5126, 34962),
        "TEXCOORD_0": g.add(m["UV"], "VEC2", 5126, 34962),
        "COLOR_0": g.add(m["C"], "VEC4", 5126, 34962),
        "JOINTS_0": g.add(m["J"], "VEC4", 5121, 34962),
        "WEIGHTS_0": g.add(m["W"], "VEC4", 5126, 34962),
    }
    idx = g.add(m["I"].reshape(-1), "SCALAR", 5125, 34963)
    nodes, ib = skeleton(g)
    nodes.append({"name": "Scoriath", "mesh": 0, "skin": 0})

    anims, meta = animations(g, clips.CLIPS)

    images = [{"name": f"scoriath_{k}", "mimeType": "image/jpeg", "bufferView": g.view((BUILD / f"{k}.jpg").read_bytes())}
              for k in ("albedo", "normal", "orm", "heat")]
    doc = {
        "asset": {"version": "2.0", "generator": "Nine Under molten/export.py"},
        "scene": 0, "scenes": [{"nodes": [0, J]}], "nodes": nodes,
        "meshes": [{"name": "Scoriath", "primitives": [{"attributes": attr, "indices": idx, "material": 0}]}],
        "skins": [{"name": "Scoriath", "joints": list(range(J)), "inverseBindMatrices": ib, "skeleton": 0}],
        "materials": [{
            "name": "scoriath_molten",
            "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "metallicRoughnessTexture": {"index": 2},
                                     "metallicFactor": 0.0, "roughnessFactor": 1.0},
            "normalTexture": {"index": 1}, "occlusionTexture": {"index": 2},
            "emissiveTexture": {"index": 3}, "emissiveFactor": [1, 1, 1]}],
        "textures": [{"source": k, "sampler": 0} for k in range(4)],
        "samplers": [{"magFilter": 9729, "minFilter": 9987, "wrapS": 33071, "wrapT": 33071}],
        "images": images, "animations": anims, "accessors": g.acc, "bufferViews": g.views,
        "buffers": [{"byteLength": 0}],
    }
    write(OUT, doc, g)
    (HERE / "clips.json").write_text(json.dumps({
        "fps": clips.FPS, "run_speed": clips.RUN_SPEED, "run_plants": [clips.RUN_FEET[s][0] for s in "lr"],
        "back_speed": clips.BACK_SPEED, "back_plants": [clips.BACK_FEET[s][0] for s in "lr"],
        "walk_speed": clips.WALK_SPEED, "walk_plants": [clips.WALK_FEET[s][0] for s in "lr"],
        "turn_degrees": clips.TURN_DEG, "joints": J, "triangles": len(m["I"]), "clips": meta}, indent=1) + "\n")
    print(OUT.name, OUT.stat().st_size // 1024, "KB", len(m["I"]), "tris", J, "joints", meta)


if sys.argv[1:]:
    for clip in sys.argv[1:]:
        clip_file(clip, moves.CLIPS if clip == "moves" else [clip])
else:
    main()
