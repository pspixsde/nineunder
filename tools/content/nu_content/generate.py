from __future__ import annotations

import shutil
from pathlib import Path

from nu_content.manifest import AssetManifest, set_status


def import_glb(m: AssetManifest, src: Path, *, select: bool = True, force: bool = False) -> Path:
    if not src.exists():
        raise FileNotFoundError(src)
    if m.status in ("cleaned", "polished", "approved") and not force:
        raise RuntimeError(
            f"Asset status is {m.status!r}; import refused without --force "
            "(will not overwrite polished .blend; raw/ only)."
        )
    raw_dir = m.root / "raw"
    raw_dir.mkdir(exist_ok=True)
    dest = raw_dir / "selected.glb" if select else raw_dir / src.name
    shutil.copy2(src, dest)
    m.generate["backend"] = m.generate.get("backend", "manual")
    m.generate["backend_version"] = m.generate.get("backend_version", "import")
    m.generate["selected"] = str(dest.relative_to(m.root)).replace("\\", "/")
    m.save()
    if m.status == "concept":
        set_status(m, "generated")
    return dest
