"""Combine --sheets build/dev/<name>_clips renders. Run with system Python and Pillow."""
import json
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

here = Path(__file__).resolve().parent
repo = here.parents[2]
font = ImageFont.truetype("segoeuib.ttf", 22)
for name in sys.argv[1:] or ("imp", "hellhound"):
    source = repo / "build/dev" / (name+"_clips")
    clips = json.loads((here / ("chr_"+name) / "clips.json").read_text())["clips"]
    w, h = Image.open(source/"idle_0.png").size
    sheet = Image.new("RGB", (8*w, (h+36)*len(clips)), "#191a20")
    draw = ImageDraw.Draw(sheet)
    for row, (clip, seconds) in enumerate(clips.items()):
        y = row*(h+36)
        draw.text((12, y+2), f"{name.upper()}    /    {clip}     {seconds:.2f} s", "#efa877", font)
        for i in range(8):
            sheet.paste(Image.open(source/f"{clip}_{i}.png"), (w*i, y+36))
    sheet.save(repo / f"docs/screenshots/v0.15.0/clips_{name}.jpg", quality=91)
