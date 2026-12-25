"""Writes clips on a creature's bare skeleton to <model>_moves.glb. The game reads a clip from there when the model
itself lacks it (clip_file.cpp), so a new clip does not cost another copy of the model in git.

Each creature's moves.py calls it with its own rig and solver.
"""
import json
import struct
from pathlib import Path

import numpy as np

MODELS = Path(__file__).resolve().parents[2] / "models" / "character"


def write(model, rig, solve, clips, fps, skip=(), shifts=("pelvis",)):
    """clips: name -> function returning (channels, frames). skip: starts of joint names that the game moves itself.
    shifts: the joints that also change their place, not only their direction."""
    blob, views, acc = bytearray(), [], []

    def add(a, kind, bounds=False):
        a = np.ascontiguousarray(a, "<f4")
        blob.extend(b"\0" * (-len(blob) % 4))
        views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": a.nbytes})
        blob.extend(a.tobytes())
        d = {"bufferView": len(views) - 1, "componentType": 5126, "count": len(a), "type": kind}
        if bounds:
            d["min"], d["max"] = [float(a.min())], [float(a.max())]
        acc.append(d)
        return len(acc) - 1

    J = len(rig.NAMES)
    ibm = np.tile(np.eye(4), (J, 1, 1))
    ibm[:, 3, :3] = -rig.REST  # column-major
    ib = add(ibm.reshape(J, 16), "MAT4")
    nodes = []
    for i, n in enumerate(rig.NAMES):
        kids = [k for k, p in enumerate(rig.PARENT) if p == i]
        nodes.append({"name": n, "translation": [float(x) for x in rig.OFFSET[i]]} | ({"children": kids} if kids else {}))

    anims, seconds = [], {}
    for name, make in clips.items():
        ch, n = make()
        q, t = solve(ch, n)[:2]
        time, one = add(np.arange(n) / fps, "SCALAR", True), add(np.zeros(1), "SCALAR", True)
        samplers, channels = [], []

        def track(node, path, v, kind):
            still = np.abs(v - v[0]).max() < 1e-5
            samplers.append({"input": one if still else time, "interpolation": "LINEAR", "output": add(v[:1] if still else v, kind)})
            channels.append({"sampler": len(samplers) - 1, "target": {"node": node, "path": path}})
        for i, joint in enumerate(rig.NAMES):
            if not joint.startswith(tuple(skip)):
                track(i, "rotation", q[:, i], "VEC4")
        for joint in shifts:
            track(rig.INDEX[joint], "translation", t[:, rig.INDEX[joint]], "VEC3")
        anims.append({"name": name, "samplers": samplers, "channels": channels})
        seconds[name] = round((n - 1) / fps, 3)

    blob.extend(b"\0" * (-len(blob) % 4))
    doc = {"asset": {"version": "2.0", "generator": "Nine Under sidecar.py"}, "scene": 0,
           "scenes": [{"nodes": [i for i, p in enumerate(rig.PARENT) if p < 0]}], "nodes": nodes,
           "skins": [{"joints": list(range(J)), "inverseBindMatrices": ib, "skeleton": 0}],
           "animations": anims, "accessors": acc, "bufferViews": views, "buffers": [{"byteLength": len(blob)}]}
    js = json.dumps(doc, separators=(",", ":")).encode()
    js += b" " * (-len(js) % 4)
    out = MODELS / f"{model}_moves.glb"
    out.write_bytes(struct.pack("<III", 0x46546C67, 2, 28 + len(js) + len(blob)) + struct.pack("<II", len(js), 0x4E4F534A) + js +
                    struct.pack("<II", len(blob), 0x004E4942) + bytes(blob))
    print(out.name, out.stat().st_size // 1024, "KB", seconds)
