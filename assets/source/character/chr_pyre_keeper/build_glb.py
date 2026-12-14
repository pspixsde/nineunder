"""Build models/character/chr_pyre_keeper.glb (Maddoc Ashgrave) from the CC0 KayKit Rogue_Hooded.

Usage (from the repo root):  python assets/source/character/chr_pyre_keeper/build_glb.py

What it does, without a Blender round trip (the rig and clips stay byte-for-byte KayKit):
  * drops the held weapons (Maddoc fights with coals and a pyre-hook drawn as VFX),
  * recolours the 8x4 palette atlas to soot / char / oxblood and adds an emissive atlas
    (ember eyes, a faint smoulder in the tunic),
  * keeps only the clips the game uses, renamed to stable ids (see CLIPS),
  * compacts the binary buffer so unused clips and meshes are really gone.
Needs Pillow and numpy.
"""

from __future__ import annotations

import io
import json
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[3]
SOURCE = HERE.parent / "kaykit_adventurers" / "Rogue_Hooded.glb"
OUTPUT = REPO / "assets" / "models" / "character" / "chr_pyre_keeper.glb"

# Held items parented to the hand slots; removed from the render.
DROP_MESH_NODES = {"Knife_Offhand", "1H_Crossbow", "2H_Crossbow", "Knife", "Throwable"}

# Stable clip id -> KayKit clip.
CLIPS = {
    "idle": "Idle",
    "run_fwd": "Running_A",
    "run_left": "Running_Strafe_Left",
    "run_right": "Running_Strafe_Right",
    "cast": "Spellcast_Shoot",
    "slash": "1H_Melee_Attack_Slice_Horizontal",
    "dash_fwd": "Dodge_Forward",
    "dash_back": "Dodge_Backward",
    "dash_left": "Dodge_Left",
    "dash_right": "Dodge_Right",
    "barrier": "Block",
    "ult": "Cheer",
    "reload": "1H_Ranged_Reload",
    "hit": "Hit_A",
    "death": "Death_A",
}

# Atlas cell (row, col) -> base sRGB colour. Each pixel keeps its brightness relative to the
# brightest part of the cell, so KayKit's soft gradients and highlight stripes survive.
# Cells were mapped from the UVs of each body part (see README.md next to this file).
RECOLOR = {
    (0, 0): "#b9aba2",  # skin highlights (nose, ears) -> pale ash
    (0, 1): "#9a8a81",  # skin -> ashen, soot-grey
    (0, 2): "#ffb04a",  # eyes -> embers
    (0, 3): "#7a716c",  # buckle -> black iron
    (0, 5): "#66493a",  # gloves, belt -> burnt leather
    (0, 6): "#573d30",  # belt strap
    (1, 0): "#7c3026",  # tunic -> oxblood
    (1, 1): "#615755",  # hood, cape -> charcoal
    (1, 7): "#4a372e",  # trousers
    (2, 3): "#55402f",  # boots
    (2, 5): "#654333",  # bracers
}
# Emissive atlas (linear-ish sRGB, added on top of lighting): eyes burn, tunic smoulders faintly.
EMISSIVE = {
    (0, 2): "#ff7a1f",
    (1, 0): "#2a0700",
}

CELL_W, CELL_H = 128, 256  # 1024 x 1024 atlas, 8 columns x 4 rows


def hex_rgb(h: str) -> np.ndarray:
    return np.array([int(h[i : i + 2], 16) for i in (1, 3, 5)], dtype=np.float32)


def recolor_atlas(png: bytes) -> tuple[bytes, bytes]:
    src = Image.open(io.BytesIO(png)).convert("RGBA")
    px = np.asarray(src).astype(np.float32)
    out = px.copy()
    emissive = np.zeros_like(px)
    emissive[..., 3] = 255.0
    for (row, col), base in RECOLOR.items():
        y0, x0 = row * CELL_H, col * CELL_W
        cell = px[y0 : y0 + CELL_H, x0 : x0 + CELL_W, :3]
        lum = cell @ np.array([0.2126, 0.7152, 0.0722], dtype=np.float32)
        ratio = np.clip(lum / max(float(np.percentile(lum, 90)), 1.0), 0.0, 1.15)[..., None]
        out[y0 : y0 + CELL_H, x0 : x0 + CELL_W, :3] = hex_rgb(base) * ratio
    for (row, col), colour in EMISSIVE.items():
        y0, x0 = row * CELL_H, col * CELL_W
        emissive[y0 : y0 + CELL_H, x0 : x0 + CELL_W, :3] = hex_rgb(colour)

    def encode(a: np.ndarray) -> bytes:
        buf = io.BytesIO()
        Image.fromarray(np.clip(a, 0, 255).astype(np.uint8), "RGBA").save(buf, "PNG", optimize=True)
        return buf.getvalue()

    return encode(out), encode(emissive)


def read_glb(path: Path) -> tuple[dict, bytes]:
    data = path.read_bytes()
    magic, version, _ = struct.unpack_from("<III", data, 0)
    if magic != 0x46546C67 or version != 2:
        sys.exit(f"{path} is not a glTF 2 binary")
    json_len, _ = struct.unpack_from("<II", data, 12)
    gltf = json.loads(data[20 : 20 + json_len])
    bin_off = 20 + json_len
    bin_len, _ = struct.unpack_from("<II", data, bin_off)
    return gltf, data[bin_off + 8 : bin_off + 8 + bin_len]


def write_glb(path: Path, gltf: dict, binary: bytes) -> None:
    js = json.dumps(gltf, separators=(",", ":")).encode()
    js += b" " * (-len(js) % 4)
    binary += b"\0" * (-len(binary) % 4)
    total = 12 + 8 + len(js) + 8 + len(binary)
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, total))
        f.write(struct.pack("<II", len(js), 0x4E4F534A) + js)
        f.write(struct.pack("<II", len(binary), 0x004E4942) + binary)


def main() -> None:
    gltf, binary = read_glb(SOURCE)

    # 1. Weapons out.
    for node in gltf["nodes"]:
        if node.get("name") in DROP_MESH_NODES:
            node.pop("mesh", None)

    # 2. Clips: keep and rename.
    by_name = {a["name"]: a for a in gltf["animations"]}
    missing = [src for src in CLIPS.values() if src not in by_name]
    if missing:
        sys.exit(f"source is missing clips: {missing}")
    gltf["animations"] = [dict(by_name[src], name=dst) for dst, src in CLIPS.items()]

    # 3. Compact meshes -> accessors -> bufferViews.
    used_meshes = sorted({n["mesh"] for n in gltf["nodes"] if "mesh" in n})
    mesh_map = {old: new for new, old in enumerate(used_meshes)}
    gltf["meshes"] = [gltf["meshes"][i] for i in used_meshes]
    for node in gltf["nodes"]:
        if "mesh" in node:
            node["mesh"] = mesh_map[node["mesh"]]

    used_acc: set[int] = set()
    for mesh in gltf["meshes"]:
        for prim in mesh["primitives"]:
            used_acc.update(prim["attributes"].values())
            if "indices" in prim:
                used_acc.add(prim["indices"])
    for skin in gltf.get("skins", []):
        if "inverseBindMatrices" in skin:
            used_acc.add(skin["inverseBindMatrices"])
    for anim in gltf["animations"]:
        for s in anim["samplers"]:
            used_acc.update((s["input"], s["output"]))
    acc_map = {old: new for new, old in enumerate(sorted(used_acc))}
    gltf["accessors"] = [gltf["accessors"][i] for i in sorted(used_acc)]
    for mesh in gltf["meshes"]:
        for prim in mesh["primitives"]:
            prim["attributes"] = {k: acc_map[v] for k, v in prim["attributes"].items()}
            if "indices" in prim:
                prim["indices"] = acc_map[prim["indices"]]
    for skin in gltf.get("skins", []):
        if "inverseBindMatrices" in skin:
            skin["inverseBindMatrices"] = acc_map[skin["inverseBindMatrices"]]
    for anim in gltf["animations"]:
        for s in anim["samplers"]:
            s["input"], s["output"] = acc_map[s["input"]], acc_map[s["output"]]

    # 4. Atlas: recolour + emissive (images become new views appended below).
    old_views = gltf["bufferViews"]
    image_view = old_views[gltf["images"][0]["bufferView"]]
    atlas_png = binary[image_view.get("byteOffset", 0) : image_view.get("byteOffset", 0) + image_view["byteLength"]]
    albedo_png, emissive_png = recolor_atlas(atlas_png)
    (HERE / "pyre_keeper_albedo.png").write_bytes(albedo_png)
    (HERE / "pyre_keeper_emissive.png").write_bytes(emissive_png)

    new_bin = bytearray()
    new_views: list[dict] = []

    def add_view(payload: bytes, template: dict | None = None) -> int:
        while len(new_bin) % 4:
            new_bin.append(0)
        view = {k: v for k, v in (template or {}).items() if k in ("byteStride", "target")}
        view.update(buffer=0, byteOffset=len(new_bin), byteLength=len(payload))
        new_bin.extend(payload)
        new_views.append(view)
        return len(new_views) - 1

    view_map: dict[int, int] = {}
    for acc in gltf["accessors"]:
        old = acc["bufferView"]
        if old not in view_map:
            v = old_views[old]
            start = v.get("byteOffset", 0)
            view_map[old] = add_view(binary[start : start + v["byteLength"]], v)
        acc["bufferView"] = view_map[old]
    gltf["images"] = [
        {"bufferView": add_view(albedo_png), "mimeType": "image/png", "name": "pyre_keeper_albedo"},
        {"bufferView": add_view(emissive_png), "mimeType": "image/png", "name": "pyre_keeper_emissive"},
    ]
    gltf["textures"] = [{"sampler": 0, "source": 0}, {"sampler": 0, "source": 1}]
    gltf["bufferViews"] = new_views
    gltf["buffers"] = [{"byteLength": len(new_bin)}]

    mat = gltf["materials"][0]
    mat["name"] = "pyre_keeper"
    mat["emissiveTexture"] = {"index": 1}
    mat["emissiveFactor"] = [1.0, 1.0, 1.0]
    mat["pbrMetallicRoughness"]["roughnessFactor"] = 0.8  # soot and cloth, not satin

    gltf["asset"] = {
        "version": "2.0",
        "generator": "Nine Under build_glb.py (from KayKit Rogue_Hooded, CC0, Kay Lousberg)",
    }
    write_glb(OUTPUT, gltf, bytes(new_bin))
    print(f"wrote {OUTPUT.relative_to(REPO)}: {OUTPUT.stat().st_size / 1024:.0f} KiB, "
          f"{len(gltf['meshes'])} meshes, {len(gltf['animations'])} clips")


if __name__ == "__main__":
    main()
