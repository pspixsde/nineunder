"""The game's fonts: fixed weights of Cinzel and EB Garamond, made to sit well in the HUD.

    python assets/source/fonts/make_fonts.py      (fontTools)

ImGui loads only the thinnest weight of a variable font, and centres text by its line box. So each weight gets a file of
its own, whose box is tight and has the capitals (which are as tall as the digits) in its exact middle: `y - size / 2`
centres a number. Cinzel's 1 is all but its capital I ("LEVEL II" for 11), so here it gets a proper flag. The changed fonts carry names of their own; their licence stays the SIL OFL (assets/fonts/OFL-*.txt).
"""
from pathlib import Path

from fontTools.pens.recordingPen import RecordingPen
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont

HERE = Path(__file__).resolve().parent
OUT = HERE.parents[1] / "fonts"

# file, source, weight, line box in ems, height of what is centred
FONTS = (
    ("NineUnderCaps-SemiBold", "Cinzel-Variable", 600, 1.348, 0.70),  # labels, names, titles
    ("NineUnderCaps-Bold", "Cinzel-Variable", 700, 1.16, 0.70),       # numbers, keys
    ("NineUnderText-Medium", "EBGaramond-Variable", 500, 1.08, 0.60),  # whatever has to be read
    ("NineUnderText-Bold", "EBGaramond-Variable", 650, 1.08, 0.60),
)


def flag_the_one(font):
    """Cinzel's 1 with the stroke of a handwritten one, down to the left of its stem."""
    drawn = RecordingPen()
    font.getGlyphSet()["one"].draw(drawn)
    points = [q for _, args in drawn.value for q in args]
    top = max(y for _, y in points)
    right = next(x for x, y in points if y == top)            # the stem's right edge,
    left = next(x for x, y in reversed(points) if 60 < y < 70)  # and its left one
    foot, shift = max(x for x, _ in points), 58
    pen = TTGlyphPen(None)
    pen.moveTo((foot + shift, 0))
    pen.lineTo((foot + shift, 14))
    pen.qCurveTo((right + shift, 14), (right + shift, 66))
    pen.lineTo((right + shift, top))
    pen.lineTo((right + shift - 34, top))
    pen.qCurveTo((left + shift - 40, 612), (8, 566))
    pen.lineTo((8, 536))
    pen.qCurveTo((left + shift - 70, 548), (left + shift, 588))
    pen.lineTo((left + shift, 66))
    pen.qCurveTo((left + shift, 14), (left + shift - 78, 14))
    pen.lineTo((left + shift - 78, 0))
    pen.closePath()
    font["glyf"]["one"] = pen.glyph()
    font["hmtx"]["one"] = (font["hmtx"]["one"][0] + shift, 8)


for name, source, weight, box, middle in FONTS:
    font = instantiateVariableFont(TTFont(HERE / f"{source}.ttf"), {"wght": weight})
    if source.startswith("Cinzel"):
        flag_the_one(font)
    em = font["head"].unitsPerEm
    up = round(em * (box + middle) / 2)
    down = round(em * box) - up
    hhea, os2 = font["hhea"], font["OS/2"]
    hhea.ascent, hhea.descent, hhea.lineGap = up, -down, 0
    os2.sTypoAscender, os2.sTypoDescender, os2.sTypoLineGap = up, -down, 0
    os2.usWinAscent, os2.usWinDescent, os2.usWeightClass = up, down, weight
    family, style = name.replace("NineUnder", "Nine Under ").split("-")
    for i, text in ((1, f"{family} {style}"), (2, "Regular"), (3, name), (4, f"{family} {style}"), (6, name), (16, family), (17, style)):
        font["name"].setName(text, i, 3, 1, 0x409)
    font.save(OUT / f"{name}.ttf")
    print(name, up, down)
