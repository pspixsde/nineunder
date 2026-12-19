"""Arrange matched-scale review sheets with Pillow after rendering both creatures.

From the repo root, for each name (imp, hellhound), run Blender 4.2 with
-b --factory-startup --python-exit-code 1 -P assets/source/character/chr_NAME/build_model.py
and then the same command with render_review.py. Append -- --lineup on the final render.
Run python assets/source/character/creature_sheets.py to publish the review images.
"""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[3]
SRC = ROOT / 'build/dev/creatures'
OUT = ROOT / 'docs/screenshots/v0.15.0'
OUT.mkdir(parents=True, exist_ok=True)
FONT = ImageFont.truetype("segoeuib.ttf",32)
INK = "#eae4db"
ACCENT = "#e69669"


def frame(name):
    return Image.open(SRC / (name+'.png')).convert('RGB')


def save(image, name):
    image.save(OUT / ('model_'+name+'.jpg'), quality=95, subsampling=0)


def turnaround(name):
    ref = Image.open(ROOT / 'references' / (name+'.jpeg')).convert('RGB')
    # Pixel heights in the drawings vs the orthographic render. Register at the feet.
    imp = name == 'imp'
    scale = (1120*1.80/2.05/1286) if imp else (1120*1.34/1.88/1046)
    bounds = [(76,948),(1020,1750),(1748,2602)] if imp else [(127,663),(680,2019),(2044,2504)]
    panels = [frame(name+'_'+tag) for tag in ('front','side','back')]
    top, bottom, feet = (0,1120,1051) if imp else (130,1070,1008)
    height = bottom-top
    width = sum(p.width for p in panels)+32
    canvas = Image.new("RGB",(width,height*2+144),"#1c1e23")
    draw = ImageDraw.Draw(canvas)
    draw.text((24,16),name.upper()+"    /    REFERENCE", fill=INK,font=FONT)
    draw.text((24,height+88),"BLENDER    /    REST POSE",fill=ACCENT,font=FONT)
    x = 0
    for (left,right),panel in zip(bounds,panels):
        # Extend only neutral margins so the sheet's printed captions stay outside the panel.
        floor = 1404 if imp else 1312
        y = round(floor-(feet-top)/scale)
        sample = ref.crop((left,max(y,0),right,min(round(y+height/scale),1420 if imp else 1350)))
        sample = sample.resize((round(sample.width*scale),round(sample.height*scale)),Image.Resampling.LANCZOS)
        pad = (panel.width-sample.width)//2
        ref_view = Image.new("RGB",(panel.width,height))
        ref_view.paste(sample,(pad,0))
        for edge,w,start in [(0,pad,0),(sample.width-1,panel.width-pad-sample.width,pad+sample.width)]:
            if w>0:
                strip = sample.crop((edge,0,edge+1,sample.height))
                ref_view.paste(strip.resize((w,sample.height)),(start,0))
        if sample.height<height:
            strip = ref_view.crop((0,sample.height-1,panel.width,sample.height))
            ref_view.paste(strip.resize((panel.width,height-sample.height)),(0,sample.height))
        canvas.paste(ref_view,(x,72))
        canvas.paste(panel.crop((0,top,panel.width,bottom)),(x,height+144))
        x += panel.width+16
    save(canvas,name)
    save(frame(name+'_face'),name+'_face')


if __name__ == '__main__':
    turnaround('imp')
    turnaround('hellhound')
    save(frame('lineup'),'lineup')
