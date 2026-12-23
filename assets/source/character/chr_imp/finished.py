"""The Imp's half of Scoriath's finisher: solves the clip `finished` against his `finisher` clip and splices
it into assets/models/character/chr_imp.glb. Mesh, textures and the other clips stay byte for byte.

Run it after export.py, or after changing finisher() in chr_scoriath/molten/clips.py, with the
molten Python environment (docs/CHARACTERS.md):

    python assets/source/character/chr_imp/finished.py [--sheet DIR]     # DIR: contact sheets, needs build/scoriath

The Imp hangs from his left palm. Its hips, hands and feet are weights on cords: keyed muscles pull them
where a living thing would put them, and stop pulling at the blow. The spine, head and jaw are keyed.
Space: the Imp's own (+Z is what it faces, Scoriath, FINISHER_GAP metres away; its left is +X).
"""
import json
import struct
import sys
from pathlib import Path

import numpy as np
from scipy.interpolate import PchipInterpolator

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[3]
sys.path.insert(0, str(HERE.parent / "chr_scoriath" / "molten"))
import clips  # noqa: E402
import rig  # noqa: E402
import solver  # noqa: E402
from rig import frame, rot, to_quat, unit, ypr  # noqa: E402

GLB = REPO / "assets/models/character/chr_imp.glb"
NAME = "finished"
FPS = clips.FPS
G, B, R, S = clips.FINISHER_GRAB, clips.FINISHER_BLOW, clips.FINISHER_RIP, clips.FINISHER_SLAM
GRIP = np.array([-.045, -.175, .045])   # what his left hand closes on, in the hand joint (game: kFinisherGrip)
THROAT = np.array([0, 1.530, .020])     # the same point on the Imp, bind pose (game: kFinisherThroat)
LET_GO = .10                            # seconds after the slam (game: kFinisherLetGo)
SUB = 8                                 # simulation steps per frame


# ---- glTF ----------------------------------------------------------------------------------------

DTYPE = {5126: "<f4", 5125: "<u4", 5123: "<u2", 5121: "u1"}
WIDTH = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


class Glb:
    def __init__(self, path):
        raw = Path(path).read_bytes()
        n = struct.unpack_from("<I", raw, 12)[0]
        self.doc, self.bin = json.loads(raw[20:20 + n]), bytearray(raw[28 + n:])

    def read(self, i):
        a = self.doc["accessors"][i]
        v = self.doc["bufferViews"][a["bufferView"]]
        w, dt = WIDTH[a["type"]], np.dtype(DTYPE[a["componentType"]])
        at, step = v.get("byteOffset", 0) + a.get("byteOffset", 0), v.get("byteStride", w * dt.itemsize)
        raw = np.frombuffer(self.bin, np.uint8, (a["count"] - 1) * step + w * dt.itemsize, at)
        rows = np.lib.stride_tricks.as_strided(raw, (a["count"], w * dt.itemsize), (step, 1))
        return np.frombuffer(rows.tobytes(), dt).reshape(a["count"], w)

    def drop(self, name):
        """Removes a clip this script appended earlier (it owns the tail of the file)."""
        d = self.doc
        old = [a for a in d["animations"] if a["name"] == name]
        if not old:
            return
        first = min(s[k] for s in old[0]["samplers"] for k in ("input", "output"))
        view = d["accessors"][first]["bufferView"]
        assert d["animations"][-1] is old[0] and d["accessors"][first]["bufferView"] == len(d["bufferViews"]) - (len(d["accessors"]) - first)
        self.bin = self.bin[:d["bufferViews"][view]["byteOffset"]]
        d["animations"].pop()
        del d["accessors"][first:], d["bufferViews"][view:]

    def add(self, a, kind, bounds=False):
        a = np.ascontiguousarray(a, "<f4")
        self.bin += b"\0" * (-len(self.bin) % 4)
        self.doc["bufferViews"].append({"buffer": 0, "byteOffset": len(self.bin), "byteLength": a.nbytes})
        self.bin += a.tobytes()
        d = {"bufferView": len(self.doc["bufferViews"]) - 1, "componentType": 5126, "count": len(a), "type": kind}
        if bounds:
            d["min"], d["max"] = [float(a.min())], [float(a.max())]
        self.doc["accessors"].append(d)
        return len(self.doc["accessors"]) - 1

    def save(self, path):
        self.bin += b"\0" * (-len(self.bin) % 4)
        self.doc["buffers"][0]["byteLength"] = len(self.bin)
        j = json.dumps(self.doc, separators=(",", ":")).encode()
        j += b" " * (-len(j) % 4)
        out = struct.pack("<III", 0x46546C67, 2, 28 + len(j) + len(self.bin))
        out += struct.pack("<II", len(j), 0x4E4F534A) + j + struct.pack("<II", len(self.bin), 0x004E4942) + self.bin
        Path(path).write_bytes(out)


class Skeleton:
    def __init__(self, glb):
        self.nodes = glb.doc["nodes"]
        skin = glb.doc["skins"][0]
        self.ids = skin["joints"]
        self.names = [self.nodes[i]["name"] for i in self.ids]
        self.index = {n: i for i, n in enumerate(self.names)}
        up = {c: i for i, n in enumerate(self.nodes) for c in n.get("children", [])}
        self.parent = [self.ids.index(up[i]) if up.get(i) in self.ids else -1 for i in self.ids]
        self.ibm = glb.read(skin["inverseBindMatrices"]).reshape(-1, 4, 4).transpose(0, 2, 1).astype(float)
        bind = np.linalg.inv(self.ibm)
        self.rest, self.turn = bind[:, :3, 3], unit(bind[:, :3, :3].transpose(0, 2, 1)).transpose(0, 2, 1)


# ---- keys ----------------------------------------------------------------------------------------

def curve(t, *keys):
    """Values through (time, value) keys, resting where two agree."""
    v = np.array([np.atleast_1d(k[1]) for k in keys], float)
    out = PchipInterpolator([k[0] for k in keys], v)(np.clip(t, keys[0][0], keys[-1][0]))
    return out[:, 0] if v.shape[1] == 1 else out


def solve():
    """Returns (skeleton, global rotations as deltas from bind (T,J,3,3), global positions (T,J,3), Scoriath's solve)."""
    sk = Skeleton(Glb(GLB))
    at = lambda n: sk.rest[sk.index[n]]  # noqa: E731
    ch, n = clips.finisher()
    his = solver.solve(ch, n)
    hand = rig.INDEX["hand_l"]
    mine = lambda p: np.stack([-p[..., 0], p[..., 1], clips.FINISHER_GAP - p[..., 2]], -1)  # noqa: E731
    grip = mine(his[3][:, hand] + his[2][:, hand] @ GRIP)
    wrist = mine(his[3][:, hand])
    fore = mine(his[3][:, rig.INDEX["lowerarm_l"]])
    fist = mine(his[3][:, rig.INDEX["hand_r"]])
    frames = np.arange(n) / FPS
    T = (n - 1) * SUB + 1
    t = np.arange(T) / (FPS * SUB)
    fine = lambda a: PchipInterpolator(frames, a)(t)  # noqa: E731
    grip, wrist, fore, fist = fine(grip), fine(wrist), fine(fore), fine(fist)

    # The throat: it flinches back from the lunge, then it goes where the palm goes.
    free = curve(t, (0, (0, 1.40, .13)), (.13, (0, 1.46, -.05)), (.3, (0, 1.42, -.08)))
    held = curve(t, (G - .07, 0), (G + .015, 1))
    throat = free + (grip - free) * held[:, None]
    down = int((S + LET_GO) * FPS * SUB)                  # there he lets go: it stays where it lies
    drop = curve(t, (S + LET_GO - .04, 0), (S + LET_GO + .06, 1))
    throat = np.where((t < t[down])[:, None], throat, throat[down]) * [1, 1, 1]
    throat[:, 1] += (.215 - throat[:, 1]) * drop
    held_down = curve(t, (S - .03, 0), (S + .03, 1))

    # Which way the chest faces. On the ground it lies on its back, a little on the side he let go of.
    face = unit(curve(t, (0, (0, 0, 1)), (.5, (.12, 0, 1)), (B, (.05, 0, 1)), (B + .07, (-.22, 0, 1)), (R, (-.10, 0, 1)),
                      (R + .12, (.05, .35, .9)), (S - .02, (.10, .95, .32)), (S + .1, (.05, 1, .12)), (S + .3, (.08, 1, .20))))
    curl = curve(t, (0, 14), (.12, -10), (G + .05, -4), (.44, 6), (.60, -6), (B, 4), (B + .06, 46), (B + .20, 20), (R - .04, 14),
                 (R + .06, -14), (S - .03, 10), (S + .05, -16), (S + .18, -2), (S + .4, -5))
    twist = curve(t, (0, 0), (.32, 12), (.48, -12), (.62, 8), (B, 0), (B + .07, -14), (R, -8), (S, 10), (S + .3, 4))
    nod = curve(t, (0, -10), (.12, -26), (G + .04, -34), (.46, -20), (.62, -28), (B, -30), (B + .06, 22), (B + .16, -10), (B + .26, 4),
                (R, 14), (R + .08, 26), (S - .02, 30), (S + .05, -30), (S + .16, -8), (S + .4, -14))
    shake = curve(t, (0, 0), (.36, 10), (.46, -13), (.55, 12), (.64, -10), (B, 0), (B + .1, -10), (R, 16), (S, 4), (S + .16, 28), (S + .4, 34))
    jaw = curve(t, (0, 4), (.12, 26), (.24, 12), (.4, 30), (.6, 22), (B, 20), (B + .05, 44), (B + .2, 34), (R, 18), (S, 30), (S + .4, 20))

    leg = np.linalg.norm(at("calf_l") - at("thigh_l")) + np.linalg.norm(at("foot_l") - at("calf_l"))
    arm = np.linalg.norm(at("lowerarm_l") - at("upperarm_l")) + np.linalg.norm(at("hand_l") - at("lowerarm_l"))
    torso = np.linalg.norm(at("pelvis") - THROAT)
    # Where the hips are from the throat: under it, until he swings the whole thing over and across his front.
    swing = unit(curve(t, (0, (0, -1, 0)), (R, (0, -1, 0)), (R + .07, (.22, -.95, -.10)), (R + .15, (.85, -.42, -.18)), (S - .03, (.97, .16, -.12)), (S + .02, (.99, -.05, -.10))))
    heave = curve(t, (R, 0), (R + .05, 1), (S + .02, 1), (S + .10, 0))
    alive = curve(t, (B - .01, 1), (B + .05, 0))
    ground = curve(t, (G, 1), (G + .12, 0))
    snap = curve(t, (B - .015, 0), (B + .01, 1), (B + .07, 1), (B + .14, 0))   # everything it has jumps shut around the claw

    dt = t[1]
    pel = np.array([0, .90, .02])
    feet = {"l": np.array([.20, .126, .10]), "r": np.array([-.19, .126, -.16])}
    hands = {"l": np.array([.36, .95, .30]), "r": np.array([-.36, .95, .30])}
    was = {"pel": pel.copy(), **{f"f{s}": feet[s].copy() for s in "lr"}, **{f"h{s}": hands[s].copy() for s in "lr"}}
    stood = {s: feet[s].copy() for s in "lr"}

    def step(key, x, goal, pull, damp, centre, reach, floor):
        """One weight: gravity, a muscle towards goal, the cord to centre, the ground."""
        v = (x - was[key]) / dt
        v += dt * (np.array([0, -9.81, 0]) + pull * (goal - x) - damp * v)
        new = x + v * dt
        off = new - centre
        far = np.linalg.norm(off)
        if far > reach:
            new = centre + off * (reach / far)
        if new[1] < floor:                        # dead weight: no bounce worth the name, and it grips
            new[1] = floor
            new[[0, 2]] = x[[0, 2]] + (new[[0, 2]] - x[[0, 2]]) * .55
        was[key] = x
        return new

    J = len(sk.names)
    D, P = np.zeros((n, J, 3, 3)), np.zeros((n, J, 3))
    sag = np.array([at("spine_01"), at("spine_02"), at("spine_03"), at("neck_01")])
    for k in range(T):
        now, a, f = t[k], alive[k], face[k]
        q = throat[k]
        # hips
        kick = np.sin(2 * np.pi * 2.6 * (now - .24))
        goal = q + torso * swing[k] + a * np.array([.05 * kick, 0, -.05 - .04 * kick]) + snap[k] * np.array([-.04, .03, -.20])
        pull = 60 + 240 * ground[k] + 60 * a + 500 * snap[k] + 1100 * heave[k]
        late = float(np.clip((now - S) / .25, 0, 1))
        pel = step("pel", pel, goal, pull * (1 - late), 6 + 20 * max(snap[k], heave[k]) + 8 * late, q, torso, .15)
        up = unit(q - pel)
        fwd = f - up * (f @ up)
        O = frame(up[None], fwd[None])[0]         # columns: up, forward, up x forward = -left... see below
        O = np.stack([np.cross(O[:, 0], O[:, 1]), O[:, 0], O[:, 1]], -1)   # left, up, forward
        c, w = curl[k], twist[k]
        base = O @ ypr(-w * .5, -c * .55, 0)[0]
        spine, r = [], base
        for part in (.30, .36, .34):
            r = r @ ypr(w * part, c * part, 0)[0]
            spine.append(r)
        neck = r @ ypr(shake[k] * .35, nod[k] * .4, 0)[0]
        head = neck @ ypr(shake[k] * .65, nod[k] * .6, shake[k] * .3)[0]
        # positions, throat first
        pos = {"pelvis": np.zeros(3)}
        chain = [("spine_01", "pelvis", base), ("spine_02", "spine_01", spine[0]), ("spine_03", "spine_02", spine[1]), ("neck_01", "spine_03", spine[2]),
                 ("Head", "neck_01", neck), ("jaw", "Head", head)]
        for name, up_, turn in chain:
            pos[name] = pos[up_] + turn @ (at(name) - at(up_))
        shift = q - (pos["neck_01"] + spine[2] @ (THROAT - at("neck_01")))
        pos = {m: p + shift for m, p in pos.items()}
        turns = {"root": np.eye(3), "pelvis": base, "spine_01": spine[0], "spine_02": spine[1], "spine_03": spine[2], "neck_01": neck, "Head": head,
                 "jaw": head @ rot("x", jaw[k])[0]}
        pos["root"] = np.zeros(3)
        for s, sx in (("l", 1.0), ("r", -1.0)):
            # shoulders ride up when it hangs by the throat
            shrug = spine[2] @ rot("z", sx * (4 + 12 * held[k] * (1 - late)))[0]
            pos[f"clavicle_{s}"] = pos["spine_03"] + spine[2] @ (at(f"clavicle_{s}") - at("spine_03"))
            sh = pos[f"clavicle_{s}"] + shrug @ (at(f"upperarm_{s}") - at(f"clavicle_{s}"))
            hip = pos["pelvis"] + base @ (at(f"thigh_{s}") - at("pelvis"))
            # legs: planted, then treading air, then nothing
            phase = 2 * np.pi * 2.6 * (now - .24) + (0 if s == "l" else 2.4)
            tread = hip + base @ np.array([sx * (.06 + .04 * np.sin(phase * .5)), -leg * (.86 + .09 * np.cos(phase)), -.10 + .34 * np.sin(phase)])
            goal = stood[s] * ground[k] + tread * (1 - ground[k])
            goal = goal * (1 - snap[k]) + (hip + np.array([sx * .10, -leg * .72, leg * .60])) * snap[k]
            goal = goal * (1 - heave[k]) + (hip + leg * swing[max(0, k - 14)] + np.array([0, sx * .12, sx * .10])) * heave[k]   # trailing behind the hips
            pull = max(900 * ground[k], 260 * a, 900 * snap[k], 150 * heave[k])
            feet[s] = step(f"f{s}", feet[s], goal, pull, 6.0 + 13 * max(a, snap[k]) + 5 * late, hip, leg * .995, .10)
            # arms: thrown up, then both claws at the wrist that holds it, then nothing
            guard = np.array([sx * .26, 1.42, .34]) if s == "l" else np.array([sx * .30, 1.30, .36])
            claw = (wrist[k] * .55 + fore[k] * .45 if s == "r" else wrist[k] * .85 + fore[k] * .15) + np.array([sx * .10, .02 + .03 * np.sin(phase * 1.7), .0])
            m = float(np.clip((now - .22) / .14, 0, 1))
            goal = guard * (1 - m) + claw * m
            goal = goal * (1 - snap[k]) + (fist[k] * .5 + (sh + np.array([sx * .16, -.1, arm * .8])) * .5) * snap[k]
            pull = max(420 * a, 1300 * snap[k])
            hands[s] = step(f"h{s}", hands[s], goal, pull, 2.0 + 18 * max(a, snap[k]) + 5 * late, sh, arm * .99, .06 + .07 * held_down[k])
            if k % SUB:
                continue
            a0, b0 = at(f"lowerarm_{s}") - at(f"upperarm_{s}"), at(f"hand_{s}") - at(f"lowerarm_{s}")
            pole = spine[2] @ np.array([sx * .8, -.45, -.55])
            pole[1] += (max(pole[1], .25) - pole[1]) * float(np.clip((now - S) / .06, 0, 1))      # the ground is under the elbows
            Ra, Rb = solver._limb(sh[None], hands[s][None], pole[None], a0, b0)
            el = sh + Ra[0] @ a0
            pos.update({f"upperarm_{s}": sh, f"lowerarm_{s}": el, f"hand_{s}": el + Rb[0] @ b0})
            turns.update({f"clavicle_{s}": shrug, f"upperarm_{s}": Ra[0], f"lowerarm_{s}": Rb[0], f"hand_{s}": Rb[0] @ rot("x", 14 - 34 * m * a)[0]})
            a0, b0 = at(f"calf_{s}") - at(f"thigh_{s}"), at(f"foot_{s}") - at(f"calf_{s}")
            pole = base @ np.array([sx * .35, 0, 1.0])
            Ra, Rb = solver._limb(hip[None], feet[s][None], pole[None], a0, b0)
            kn = hip + Ra[0] @ a0
            flat, hang = np.eye(3), Rb[0] @ rot("x", 34)[0]
            foot = rig.slerp_half(flat[None], hang[None], float(np.clip((feet[s][1] - .14) / .26, 0, 1)))[0]
            an = kn + Rb[0] @ b0
            pos.update({f"thigh_{s}": hip, f"calf_{s}": kn, f"foot_{s}": an, f"ball_{s}": an + foot @ (at(f"ball_{s}") - at(f"foot_{s}"))})
            turns.update({f"thigh_{s}": Ra[0], f"calf_{s}": Rb[0], f"foot_{s}": foot, f"ball_{s}": foot})
        if k % SUB == 0:
            i = k // SUB
            # claws: splayed in panic, clenched at the blow, then slack
            clench = -10 + 6 * np.sin(phase * 1.3) * a + 34 * snap[k] + 14 * late
            for s, sx in (("l", 1.0), ("r", -1.0)):
                for f in ("thumb", "index", "middle", "ring"):
                    way = 1 if f == "thumb" else -1
                    turns[f"{f}_01_{s}"] = turns[f"hand_{s}"] @ rot("z", way * sx * clench)[0]
                    turns[f"{f}_02_{s}"] = turns[f"{f}_01_{s}"] @ rot("z", way * sx * clench * 1.2)[0]
                    for m, up_ in ((f"{f}_01_{s}", f"hand_{s}"), (f"{f}_02_{s}", f"{f}_01_{s}")):
                        pos[m] = pos[up_] + turns[up_] @ (at(m) - at(up_))
            # the strings of sludge hang plumb until it lies on its back
            pos["drool"] = pos["jaw"] + turns["jaw"] @ (at("drool") - at("jaw"))
            turns["drool"] = rig.slerp_half(np.eye(3)[None], turns["jaw"][None], late)[0]
            for m, j in sk.index.items():
                D[i, j], P[i, j] = turns[m], pos[m]
    return sk, D, P, his


def splice(sk, D, P):
    glb = Glb(GLB)
    glb.drop(NAME)
    n = len(D)
    world = D @ sk.turn                                       # joint frames
    time = glb.add(np.arange(n) / FPS, "SCALAR", True)
    samplers, channels = [], []
    for j, name in enumerate(sk.names):
        p = sk.parent[j]
        if name == "root":
            continue
        local = world[:, j] if p < 0 else np.swapaxes(world[:, p], -1, -2) @ world[:, j]
        q = to_quat(local)
        for i in range(1, n):
            q[i] *= np.sign(q[i] @ q[i - 1]) or 1
        tracks = [("rotation", q, "VEC4")]
        if name == "pelvis":
            x = np.einsum("tba,tb->ta", world[:, p], P[:, j] - P[:, p]) if p >= 0 else P[:, j]
            tracks.append(("translation", x, "VEC3"))
        for path, v, kind in tracks:
            samplers.append({"input": time, "interpolation": "LINEAR", "output": glb.add(v, kind)})
            channels.append({"sampler": len(samplers) - 1, "target": {"node": sk.ids[j], "path": path}})
    glb.doc["animations"].append({"name": NAME, "samplers": samplers, "channels": channels})
    glb.save(GLB)
    meta = json.loads((HERE / "clips.json").read_text())
    meta["clips"][NAME] = round((n - 1) / FPS, 3)
    (HERE / "clips.json").write_text(json.dumps(meta, indent=2) + "\n", newline="\n")


# ---- pictures ------------------------------------------------------------------------------------

def skinned(P0, J, W, turns, pos, rest):
    t = pos - np.einsum("jab,jb->ja", turns, rest)
    out = np.zeros_like(P0)
    for k in range(J.shape[1]):
        out += W[:, k:k + 1] * (np.einsum("vab,vb->va", turns[J[:, k]], P0) + t[J[:, k]])
    return out


class Pair:
    """Both of them on one stage, in Scoriath's space."""

    def __init__(self, w=300, h=330):
        import io

        import preview
        from PIL import Image
        self.sk, self.D, self.P, self.his = solve()
        self.meshes = []
        for path in (REPO / "assets/models/character/chr_scoriath.glb", GLB):
            g = Glb(path)
            prim = g.doc["meshes"][0]["primitives"][0]
            at = prim["attributes"]
            P0, J, W, I = (g.read(at["POSITION"]).astype(float), g.read(at["JOINTS_0"]).astype(int), g.read(at["WEIGHTS_0"]).astype(float), g.read(prim["indices"]).astype(int).reshape(-1, 3))
            m = g.doc["materials"][prim["material"]]["pbrMetallicRoughness"]["baseColorTexture"]["index"]
            v = g.doc["bufferViews"][g.doc["images"][g.doc["textures"][m]["source"]]["bufferView"]]
            tex = np.asarray(Image.open(io.BytesIO(bytes(g.bin[v["byteOffset"]:v["byteOffset"] + v["byteLength"]]))).convert("RGB")) / 255.
            uv = g.read(at["TEXCOORD_0"]) % 1.0
            C = tex[(uv[:, 1] * (len(tex) - 1)).astype(int), (uv[:, 0] * (tex.shape[1] - 1)).astype(int)]
            self.meshes.append((P0, J, W, I, C))
        a, b = self.meshes
        self.view = preview.View(w, h)
        self.view.mesh(np.concatenate([a[0], b[0]]), np.concatenate([a[4] ** 2.2 * .8 + .02, b[4] ** 2.2 * .7 + np.array([.05, .22, .12])]), np.concatenate([a[3], b[3] + len(a[0])]))

    def posed(self, f):
        a, b = self.meshes
        x = skinned(*a[:3], self.his[2][f], self.his[3][f], rig.REST)
        y = skinned(*b[:3], self.D[f], self.P[f], self.sk.rest)
        return np.concatenate([x, np.stack([-y[:, 0], y[:, 1], clips.FINISHER_GAP - y[:, 2]], -1)]), y

    def sheet(self, out, times, yaws, cols=None, **kw):
        from PIL import Image, ImageDraw
        kw = {"center": (0, 1.12, .5), "height": 2.9} | kw
        ims = []
        poses = {f: self.posed(f)[0] for f in (int(round(x * FPS)) for x in times)}
        for yaw in yaws:
            for f, p in poses.items():
                im = self.view.shot(p, yaw, **kw)
                ImageDraw.Draw(im).text((4, 4), f"{f / FPS:.2f}", fill=(255, 255, 0))
                ims.append(im)
        cols = cols or len(times)
        w, h = ims[0].size
        o = Image.new("RGB", (w * cols, h * -(-len(ims) // cols)))
        for i, im in enumerate(ims):
            o.paste(im, (i % cols * w, i // cols * h))
        o.save(out)


def main():
    if "--sheet" in sys.argv:
        folder = Path(sys.argv[sys.argv.index("--sheet") + 1])
        folder.mkdir(parents=True, exist_ok=True)
        Pair().sheet(folder / "finisher.png", np.linspace(0, clips.FINISHER_DUR, 12), (90, 215))
    sk, D, P, _ = solve()
    splice(sk, D, P)
    lowest = min(skinned(*[Glb(GLB).read(Glb(GLB).doc["meshes"][0]["primitives"][0]["attributes"][k]).astype(t) for k, t in
                           (("POSITION", float), ("JOINTS_0", int), ("WEIGHTS_0", float))], D[f], P[f], sk.rest)[:, 1].min() for f in range(0, len(D), 6))
    print(f"{NAME}: {len(D)} frames, lowest point {lowest:.3f} m")


if __name__ == "__main__":
    main()
