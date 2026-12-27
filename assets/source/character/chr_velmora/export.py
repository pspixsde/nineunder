"""Last step: writes her.

  assets/models/character/chr_velmora.glb    materials velmora_shell, velmora_flesh, velmora_hive (the wall and its webs), velmora_eyes
  clips.json                                 what the game needs to know: clips, blows, eyes, reach
"""
import json
import struct

import numpy as np

import clips
import rig
import shape
import solver
from build_body import OUT, SHEETS

MODELS = clips.HERE.parents[2] / "models" / "character"
GLOW = .75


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
        a = np.ascontiguousarray(a, {5126: "<f4", 5123: "<u2", 5125: "<u4", 5121: "u1"}[ctype])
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


def write(path, m, motion):
    g, J = Glb(), len(rig.NAMES)
    prims = []
    for k in range(len(SHEETS)):
        use, idx = np.unique(m["I"][m["sheet"] == k], return_inverse=True)
        prims.append({"attributes": {
            "POSITION": g.add(m["P"][use], "VEC3", 5126, 34962, True), "NORMAL": g.add(m["N"][use], "VEC3", 5126, 34962), "TANGENT": g.add(m["T"][use], "VEC4", 5126, 34962),
            "TEXCOORD_0": g.add(m["UV"][use], "VEC2", 5126, 34962), "COLOR_0": g.add(np.round(np.clip(m["C"][use], 0, 1) * 255), "VEC4", 5121, 34962, unit=True),
            "JOINTS_0": g.add(m["J"][use], "VEC4", 5121, 34962), "WEIGHTS_0": g.add(bytes_of_weights(m["W"][use]), "VEC4", 5121, 34962, unit=True)},
            "indices": g.add(idx.reshape(-1), "SCALAR", 5125, 34963), "material": k})
    ibm = np.tile(np.eye(4), (J, 1, 1))
    ibm[:, 3, :3] = -rig.REST                                                                  # column-major
    ib = g.add(ibm.reshape(J, 16), "MAT4", 5126)
    nodes = []
    for i, n in enumerate(rig.NAMES):
        d = {"name": n, "translation": [float(x) for x in rig.OFFSET[i]]}
        if n.startswith("gore_"):                                                              # unless a clip says otherwise there is no wound
            d["scale"] = [rig.HIDDEN] * 3
        kids = [k for k, p in enumerate(rig.PARENT) if p == i]
        if kids:
            d["children"] = kids
        nodes.append(d)
    nodes.append({"name": "Velmora", "mesh": 0, "skin": 0})
    rest = {"rotation": np.array([0, 0, 0, 1.0]), "scale": np.ones(3)}
    anims = []
    for clip, (q, t, s) in motion.items():
        n = len(q)
        time, one = g.add(np.arange(n) / clips.FPS, "SCALAR", 5126, None, True), g.add(np.array([0.0]), "SCALAR", 5126, None, True)
        samplers, channels = [], []

        def track(node, path_, v, kind, base):
            still = np.abs(v - v[0]).max() < 2e-5
            if still and np.abs(v[0] - base).max() < 2e-5 and path_ != "rotation":              # as the node already has it
                return
            samplers.append({"input": one if still else time, "interpolation": "LINEAR", "output": g.add(v[:1] if still else v, kind, 5126)})
            channels.append({"sampler": len(samplers) - 1, "target": {"node": node, "path": path_}})
        only = clip.startswith("eyes")
        for i, name in enumerate(rig.NAMES):
            if only and not name.startswith(("eye_", "lid", "gore_")):
                continue
            track(i, "rotation", q[:, i], "VEC4", rest["rotation"])
            track(i, "translation", t[:, i], "VEC3", rig.OFFSET[i])
            if i in rig.SCALED:
                track(i, "scale", np.repeat(s[:, i, None], 3, 1), "VEC3", np.full(3, np.nan))
        anims.append({"name": clip, "samplers": samplers, "channels": channels})
    maps = [(s, k) for s in SHEETS for k in ("albedo", "normal", "orm")] + [("eyes", "emissive")]
    images = [{"name": f"velmora_{s}_{k}", "mimeType": "image/jpeg", "bufferView": g.view((OUT / f"{s}_{k}.jpg").read_bytes())} for s, k in maps]
    mats = [{"name": f"velmora_{s}", "pbrMetallicRoughness": {"baseColorTexture": {"index": 3 * i}, "metallicRoughnessTexture": {"index": 3 * i + 2}, "metallicFactor": 1.0, "roughnessFactor": 1.0},
             "normalTexture": {"index": 3 * i + 1}, "occlusionTexture": {"index": 3 * i + 2}} for i, s in enumerate(SHEETS)]
    mats[-1].update({"emissiveTexture": {"index": len(maps) - 1}, "emissiveFactor": [1, 1, 1], "extensions": {"KHR_materials_emissive_strength": {"emissiveStrength": GLOW}}})
    doc = {
        "asset": {"version": "2.0", "generator": "Nine Under chr_velmora/export.py"}, "extensionsUsed": ["KHR_materials_emissive_strength"],
        "scene": 0, "scenes": [{"nodes": [0, J]}], "nodes": nodes, "meshes": [{"name": "Velmora", "primitives": prims}],
        "skins": [{"name": "Velmora", "joints": list(range(J)), "inverseBindMatrices": ib, "skeleton": 0}], "materials": mats,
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


def facts():
    """clips.json. Places are metres from the foot of the wall she grows out of: x her left, y up, z into the room."""
    r = lambda v: [round(float(x), 2) for x in v]  # noqa: E731
    events = {}
    for k, es in clips.EVENTS.items():
        if not es:
            continue
        R, X, S = clips.solved(k)
        out = []
        for e in es:
            f = min(int(round(e["t"] * clips.FPS)), len(R) - 1)
            if e["what"].startswith("hit"):
                if e.get("limb") == "leg":
                    at = X[f, rig.INDEX[f"leg_f{e['side']}_foot"]]
                elif e.get("limb") == "jaws":
                    j = rig.INDEX["jaw"]
                    at = X[f, j] + R[f, j] @ (np.array([0, 8.6, 11.9]) - rig.REST[j])
                else:
                    at = solver.tip(R[f:f + 1], X[f:f + 1], e["side"])[0]
                e = {**e, "at": r(at)}
            out.append(e)
        events[k] = out
    paths = {}
    for k in clips.CLIPS:                                                                      # where a scythe is while it strikes, every 1/30 s: wrist and tip
        if k.endswith("_strike") and k.startswith(("slam", "sweep", "pierce", "crush")):
            R, X, _ = clips.solved(k)
            for s in ("lr" if k.startswith("crush") else k.split("_")[1]):
                paths.setdefault(k, {})[s] = [[*r(w), *r(t)] for w, t in zip(X[::2, rig.INDEX[f"arm_{s}_blade"]], solver.tip(R, X, s)[::2])]
    eyes = [{"name": n, "joint": f"eye_{n}", "lids": [f"lidu_{n}", f"lidl_{n}"], "wound": f"gore_{n}", "on": rig.EYE_HOST[n[:4]], "at": r(c), "radius": rad, "looks": r(shape.unit(g))} for n, c, rad, g, _ in shape.EYES]
    return {"fps": clips.FPS, "joints": len(rig.NAMES), "loops": sorted(clips.LOOPS), "clips": {k: clips.length(k) for k in clips.CLIPS}, "events": events, "scythes": paths, "eyes": eyes}


def main():
    assert rig.PARENT[0] < 0 and all(p >= 0 for p in rig.PARENT[1:])
    q = np.load(OUT / "mesh.npz")
    m = {k: q[k] for k in q}
    write(MODELS / "chr_velmora.glb", m, {n: solver.local(*clips.solved(n)) for n in clips.CLIPS})
    f = facts()
    f["triangles"] = len(m["I"])
    text = json.dumps(f, indent=1)
    import re
    text = re.sub(r"\[\s+([^\[\]{}]*?)\s+\]", lambda k: "[" + re.sub(r"\s+", " ", k[1]) + "]", text)          # short lists on one line
    (clips.HERE / "clips.json").write_text(text + "\n", newline="\n")


if __name__ == "__main__":
    main()
