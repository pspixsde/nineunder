"""Step 4 of the nest: mesh, textures and clips -> assets/models/character/chr_nest.glb"""
import numpy as np

import nest_rig as rig
from sculpt import BUILD, MODELS, write_glb

FPS = 30


def main():
    q = np.load(BUILD / "nest_mesh.npz")
    material = {"name": "nest", "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "metallicRoughnessTexture": {"index": 2}, "metallicFactor": 1, "roughnessFactor": 1},
                "normalTexture": {"index": 1}, "occlusionTexture": {"index": 2}}
    try:
        import nest_clips
        clips = nest_clips.solved()
    except ImportError:
        clips = {}
    write_glb(MODELS / "chr_nest.glb", "chr_nest", (rig.NAMES, rig.PARENT, rig.REST), [{k: q[k] for k in ("P", "N", "T", "UV", "J", "W", "I")} | {"material": 0}], [material],
              [BUILD / f"nest_{w}.jpg" for w in ("albedo", "normal", "orm")], clips, FPS)
    table()


def table():
    """The holes as the game needs them: where they are, which way out, how wide."""
    f = lambda v: ", ".join(f"{x:.3f}f" for x in v)
    rows = "\n".join(f"    NestHole{{{{{f(h['at'])}}}, {{{f(h['out'])}}}, {h['wide']:.3f}f}}," for h in rig.HOLES)
    (MODELS.parents[2] / "game/src/nest_holes.cpp").write_text(f"""// Written by assets/source/character/chr_hive/nest_export.py. Do not edit.
#include "swarm.hpp"

namespace nine {{

const std::array<NestHole, kNestHoles> kNestHoleTable{{{{
{rows}
}}}};

}} // namespace nine
""", newline="\n")


if __name__ == "__main__":
    main()
