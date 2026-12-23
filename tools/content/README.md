# nu-content

Optional Python CLI for standalone props. The current character and environment builds use the [asset pipeline](../../docs/ASSET_PIPELINE.md).

```powershell
uv sync
uv run nu-content --help
```

Environment:

| Variable | Default | Meaning |
|----------|---------|---------|
| `NU_BLENDER` | `blender` on PATH | Path to Blender LTS 4.2 |
| `NU_COMFYUI_URL` | `http://127.0.0.1:8188` | Legacy generation commands only |
| `NU_GLTF_VALIDATOR` | `gltf_validator` on PATH | Khronos validator CLI |
| `NU_REPO_ROOT` | auto (two levels up) | Nine Under repo root |

## Example

From `tools/content` with Blender 4.2 available, use an unused asset ID.

```powershell
uv run nu-content make-primitive prop_example --category prop
uv run nu-content process prop_example
uv run nu-content export prop_example
uv run nu-content validate prop_example
```
