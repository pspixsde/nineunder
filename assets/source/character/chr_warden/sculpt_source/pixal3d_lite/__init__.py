"""Pixal3D multi-view conditioning that fits a 16 GB PC: features in half precision, and the texture stage reuses the shape stage's 512 map."""
import torch
import comfy.model_management, comfy.utils
import comfy_extras.nodes_trellis2 as t

_kept = {}
def upsample(naf_model, lr_feat, composites, image_size, naf_target, out_device, compute_device):
    if naf_model is None: return None
    if naf_target[0] > 512: return _kept.pop(image_size)
    comfy.model_management.load_model_gpu(naf_model)
    inner = naf_model.model; dt = next(inner.parameters()).dtype
    out = torch.empty((len(composites), lr_feat.shape[1], *naf_target), device="cpu", dtype=torch.float16)
    for i, c in enumerate(composites):
        img = comfy.utils.common_upscale(c, image_size, image_size, "lanczos", "disabled").to(compute_device, dt)
        out[i:i+1] = inner(img, lr_feat[i:i+1].to(compute_device, dt), naf_target).to("cpu", torch.float16)
    _kept[image_size] = out
    return out
t._naf_upsample = upsample

class Lite:
    @classmethod
    def INPUT_TYPES(s): return {"required": {"clip_vision_model": ("CLIP_VISION",), "fov": ("FLOAT", {"default": 20.0}), "front": ("IMAGE",), "left": ("IMAGE",), "back": ("IMAGE",)}}
    RETURN_TYPES = ("CONDITIONING", "CONDITIONING"); FUNCTION = "go"; CATEGORY = "x"
    def go(self, clip_vision_model, fov, front, left, back):
        r = t.Pixal3DMultiViewConditioning.execute(clip_vision_model, fov, front=front, left=left, back=back)
        _kept.clear()
        return tuple(r.args)
NODE_CLASS_MAPPINGS = {"Pixal3DMultiViewLite": Lite}
