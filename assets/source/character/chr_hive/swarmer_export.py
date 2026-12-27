"""Step 4: mesh, textures and clips -> assets/models/character/chr_swarmer.glb"""
import sys

import numpy as np

import swarmer_rig as rig
from sculpt import BUILD, MODELS, write_glb

FPS = 60


def materials():
    def one(name, k, **more):
        return {"name": name, "pbrMetallicRoughness": {"baseColorTexture": {"index": k}, "metallicRoughnessTexture": {"index": k + 2}, "metallicFactor": 1, "roughnessFactor": 1},
                "normalTexture": {"index": k + 1}, "occlusionTexture": {"index": k + 2}} | more
    return [one("swarmer", 0), one("wing", 3, alphaMode="BLEND")]


def main():
    q = np.load(BUILD / "swarmer_mesh.npz")
    prims = [{k: q[f"{p}/{k}"] for k in ("P", "N", "T", "UV", "J", "W", "I")} | {"material": m} for m, p in enumerate(("body", "wing"))]
    images = [BUILD / f"swarmer_{w}.jpg" for w in ("albedo", "normal", "orm")] + [BUILD / "wing_albedo.png", BUILD / "wing_normal.jpg", BUILD / "wing_orm.jpg"]
    try:
        import swarmer_clips
        clips = swarmer_clips.solved()
    except ImportError:
        clips = {}
    write_glb(MODELS / "chr_swarmer.glb", "chr_swarmer", (rig.NAMES, rig.PARENT, rig.REST), prims, materials(), images, clips, FPS)


if __name__ == "__main__":
    main()
