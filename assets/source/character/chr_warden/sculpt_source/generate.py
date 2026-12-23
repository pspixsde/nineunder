"""The two raw sculpts: queues one in a running ComfyUI (Pixal3D / TRELLIS.2, about 8 GB of graphics memory).

  python generate.py body [fov] [seed]        python generate.py head

The pictures are the three views of references/warden-sheet-no-weapon-or-lantern.jpeg, cut out by views.py.
The GLB it writes (200 to 340 MB) goes through ../clean_sculpt.py. Seeds are fixed, but another version of
ComfyUI may give another sculpt.
"""
import json
import sys
import urllib.error
import urllib.request
from pathlib import Path

HOST = "http://127.0.0.1:8188"
HERE = Path(__file__).resolve().parent
part = sys.argv[1]
fov = float(sys.argv[2]) if len(sys.argv) > 2 else 20.0
seed = int(sys.argv[3]) if len(sys.argv) > 3 else 7
views = ["front", "left", "back"]


def upload(path):
    edge = "nine-under-warden"
    body = (f'--{edge}\r\nContent-Disposition: form-data; name="overwrite"\r\n\r\ntrue\r\n--{edge}\r\nContent-Disposition: form-data; '
            f'name="image"; filename="{path.name}"\r\nContent-Type: image/png\r\n\r\n').encode() + path.read_bytes() + f"\r\n--{edge}--\r\n".encode()
    urllib.request.urlopen(urllib.request.Request(HOST + "/upload/image", body, {"Content-Type": f"multipart/form-data; boundary={edge}"})).read()


g = {}


def n(id, t, **k):
    g[id] = {"class_type": t, "inputs": k}


def L(i, s=0):
    return [i, s]


def ks(id, model, pos, neg, lat, seed, steps, cfg, sch):
    n(id, "KSampler", model=L(model), seed=seed, steps=steps, cfg=cfg, sampler_name="euler", scheduler=sch, positive=pos, negative=neg,
      latent_image=lat, denoise=1)


for v in views:
    upload(HERE / f"warden_{part}_{v}.png")
    n(v, "LoadImage", image=f"warden_{part}_{v}.png")
n("cv", "CLIPVisionLoader", clip_name="dino_v3_L_naf_fp32.safetensors")
n("cond", "Pixal3DMultiViewLite", clip_vision_model=L("cv"), fov=fov, **{v: L(v) for v in views})
n("unet", "UNETLoader", unet_name="pixal3d_int8_convrot.safetensors", weight_dtype="default")
n("sv", "VAELoader", vae_name="trellis_2_shape_vae_bf16.safetensors")
n("tv", "VAELoader", vae_name="trellis_2_texture_vae_bf16.safetensors")
n("o1", "CFGOverride", model=L("unet"), cfg=1, start_percent=.667, end_percent=1)
n("r1", "RescaleCFG", model=L("o1"), multiplier=.7)
n("m1", "ModelSamplingSD3", model=L("r1"), shift=5)
n("o2", "CFGOverride", model=L("unet"), cfg=1, start_percent=.769, end_percent=1)
n("r2", "RescaleCFG", model=L("o2"), multiplier=.5)
n("l0", "EmptyTrellis2LatentStructure", batch_size=1)
ks("k1", "m1", L("cond"), L("cond", 1), L("l0"), seed, 12, 7.5, "normal")
n("vox", "VaeDecodeStructureTrellis2", samples=L("k1"), vae=L("sv"), resolution="32")
n("ss", "Trellis2ShapeStage", positive=L("cond"), negative=L("cond", 1), voxel=L("vox"))
ks("k2", "r2", L("ss"), L("ss", 1), L("ss", 2), 42, 20, 7.5, "normal")
n("up", "Trellis2UpsampleStage", positive=L("ss"), negative=L("ss", 1), shape_latent=L("k2"), vae=L("sv"), target_resolution=1536)
ks("k3", "r2", L("up"), L("up", 1), L("up", 2), 42, 12, 7.5, "simple")
n("mesh", "VaeDecodeShapeTrellis", samples=L("k3"), vae=L("sv"))
n("ts", "Trellis2TextureStage", positive=L("up"), negative=L("up", 1), shape_latent=L("k3"))
ks("k4", "unet", L("ts"), L("ts", 1), L("ts", 2), 43, 12, 1, "normal")
n("col", "VaeDecodeTextureTrellis", samples=L("k4"), vae=L("tv"), shape_subdivides=L("mesh", 1))
n("p", "PaintMesh", mesh=L("mesh"), voxel_colors=L("col"))
n("out", "SaveGLB", mesh=L("p"), filename_prefix=f"warden_{part}_{fov:g}_{seed}")
r = urllib.request.Request(HOST + "/prompt", json.dumps({"prompt": g}).encode(), {"Content-Type": "application/json"})
try:
    print(urllib.request.urlopen(r).read().decode())
except urllib.error.HTTPError as e:
    print(e.read().decode()[:3000])
    sys.exit(1)
