"""Step 4: solve every clip and write assets/models/character/chr_imp.glb and clips.json. Then run finished.py."""
import json
import struct

import numpy as np

import imp_clips
import imp_rig as rig
import imp_solver
from imp_rig import OUT

REPO = OUT.parents[1]
HERE = REPO / "assets" / "source" / "character" / "chr_imp"
MODEL = REPO / "assets" / "models" / "character" / "chr_imp.glb"
MAPS = ("albedo", "normal", "orm", "emissive")


class Glb:
    def __init__(self):
        self.bin, self.views, self.acc = bytearray(), [], []

    def view(self, raw, target=None):
        self.bin += b"\0" * (-len(self.bin) % 4)
        v = {"buffer": 0, "byteOffset": len(self.bin), "byteLength": len(raw)}
        if target:
            v["target"] = target
        self.bin += raw
        self.views.append(v)
        return len(self.views) - 1

    def add(self, a, kind, ctype=5126, target=None, bounds=False):
        a = np.ascontiguousarray(a, {5126: "<f4", 5123: "<u2", 5125: "<u4", 5121: "u1"}[ctype])
        d = {"bufferView": self.view(a.tobytes(), target), "componentType": ctype, "count": len(a), "type": kind}
        if bounds:
            f = a.reshape(len(a), -1)
            d["min"], d["max"] = [float(x) for x in f.min(0)], [float(x) for x in f.max(0)]
        self.acc.append(d)
        return len(self.acc) - 1


def main():
    g = Glb()
    m = np.load(OUT / "mesh.npz")
    J = len(rig.NAMES)
    attr = {"POSITION": g.add(m["P"], "VEC3", target=34962, bounds=True), "NORMAL": g.add(m["N"], "VEC3", target=34962),
            "TANGENT": g.add(m["T"], "VEC4", target=34962), "TEXCOORD_0": g.add(m["UV"], "VEC2", target=34962),
            "JOINTS_0": g.add(m["J"], "VEC4", 5121, 34962), "WEIGHTS_0": g.add(m["W"], "VEC4", target=34962)}
    idx = g.add(m["I"].reshape(-1), "SCALAR", 5125, 34963)
    ibm = np.tile(np.eye(4), (J, 1, 1))
    ibm[:, 3, :3] = -rig.REST  # column-major
    ib = g.add(ibm.reshape(J, 16), "MAT4")
    nodes = []
    for i, n in enumerate(rig.NAMES):
        d = {"name": n, "translation": [float(x) for x in rig.OFFSET[i]]}
        kids = [k for k, p in enumerate(rig.PARENT) if p == i]
        nodes.append(d | ({"children": kids} if kids else {}))
    nodes.append({"name": "Imp", "mesh": 0, "skin": 0})

    anims, meta, worst = [], {}, 0
    for name, make in imp_clips.CLIPS.items():
        ch, n = make()
        q, t, R, X = imp_solver.solve(ch, n)
        if name in imp_clips.LOOPS:
            seam = np.abs(R[0] - R[-1]).max()
            assert seam < .02, (name, seam)
            q[-1], t[-1] = q[0] * np.sign((q[0] * q[-1]).sum(-1, keepdims=True)), t[0]
        c = (np.einsum("tjab,tjab->tj", R[1:], R[:-1]) - 1) / 2
        turn = np.degrees(np.arccos(np.clip(c, -1, 1)))
        k = np.unravel_index(turn.argmax(), turn.shape)
        print(f"{name:12s} {(n - 1) / imp_clips.FPS:.2f} s   fastest turn {turn.max():5.1f} deg a frame ({rig.NAMES[k[1]]} at {k[0] / imp_clips.FPS:.2f})")
        time, one = g.add(np.arange(n) / imp_clips.FPS, "SCALAR", bounds=True), g.add(np.array([0.0]), "SCALAR", bounds=True)
        samplers, channels = [], []

        def track(node, path, v, kind):
            still = np.abs(v - v[0]).max() < 1e-5
            samplers.append({"input": one if still else time, "interpolation": "LINEAR", "output": g.add(v[:1] if still else v, kind)})
            channels.append({"sampler": len(samplers) - 1, "target": {"node": node, "path": path}})
        for i in range(1, J):
            track(i, "rotation", q[:, i], "VEC4")
        track(rig.INDEX["pelvis"], "translation", t[:, rig.INDEX["pelvis"]], "VEC3")
        anims.append({"name": name, "samplers": samplers, "channels": channels})
        meta[name] = round((n - 1) / imp_clips.FPS, 3)

    images = [{"name": f"imp_{k}", "mimeType": "image/jpeg", "bufferView": g.view((OUT / f"{k}.jpg").read_bytes())} for k in MAPS]
    doc = {
        "asset": {"version": "2.0", "generator": "Nine Under chr_imp/export.py"},
        "scene": 0, "scenes": [{"nodes": [0, J]}], "nodes": nodes,
        "meshes": [{"name": "Imp", "primitives": [{"attributes": attr, "indices": idx, "material": 0}]}],
        "skins": [{"name": "Imp", "joints": list(range(J)), "inverseBindMatrices": ib, "skeleton": 0}],
        "materials": [{
            "name": "imp_skin",
            "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "metallicRoughnessTexture": {"index": 2}, "metallicFactor": 0.0, "roughnessFactor": 1.0},
            "normalTexture": {"index": 1}, "occlusionTexture": {"index": 2}, "emissiveTexture": {"index": 3}, "emissiveFactor": [1, 1, 1]}],
        "textures": [{"source": k, "sampler": 0} for k in range(4)],
        "samplers": [{"magFilter": 9729, "minFilter": 9987, "wrapS": 33071, "wrapT": 33071}],
        "images": images, "animations": anims, "accessors": g.acc, "bufferViews": g.views, "buffers": [{"byteLength": 0}],
    }
    g.bin += b"\0" * (-len(g.bin) % 4)
    doc["buffers"][0]["byteLength"] = len(g.bin)
    js = json.dumps(doc, separators=(",", ":")).encode()
    js += b" " * (-len(js) % 4)
    MODEL.write_bytes(struct.pack("<III", 0x46546C67, 2, 28 + len(js) + len(g.bin)) + struct.pack("<II", len(js), 0x4E4F534A) + js
                      + struct.pack("<II", len(g.bin), 0x004E4942) + bytes(g.bin))
    (HERE / "clips.json").write_text(json.dumps({
        "fps": imp_clips.FPS, "walk_speed": imp_clips.WALK_SPEED, "run_speed": imp_clips.RUN_SPEED, "back_speed": imp_clips.BACK_SPEED,
        "joints": J, "triangles": len(m["I"]), "clips": meta}, indent=2) + "\n", newline="\n")
    print(MODEL.name, MODEL.stat().st_size // 1024, "KB", len(m["I"]), "triangles", J, "joints")


main()
