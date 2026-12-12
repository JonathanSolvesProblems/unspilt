"""Assets for unspilt-screen, the Pi's own display (src/screen/).

  python3 host/screen_assets.py [out_dir]        default build/screen

Writes, for the target's /data/unspilt/screen:
  fonts/display.ttf, ui.ttf, ui-bold.ttf   Ysabeau and Ysabeau Office, static instances of the
                                           variable web fonts (web/fonts), plus their OFL
  art/<grip>.rgba                          each grip painting (web/art/*.webp) at the size the
                                           screen draws it, premultiplied RGBA with an 12-byte
                                           header: b"URGB", width, height (uint32 little-endian)

Needs Pillow (with WebP), fontTools and brotli (for WOFF2).
"""
import pathlib
import shutil
import struct
import sys

from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont
from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "build" / "screen"
ART_W, ART_H = 1020, 680            # the painting's box on the 1920 x 1080 frame
FONTS = {"display.ttf": ("Ysabeau-var.woff2", 640),
         "ui.ttf": ("YsabeauOffice-var.woff2", 430),
         "ui-bold.ttf": ("YsabeauOffice-var.woff2", 640)}


def fonts():
    d = OUT / "fonts"
    d.mkdir(parents=True, exist_ok=True)
    for name, (src, wght) in FONTS.items():
        f = TTFont(ROOT / "web" / "fonts" / src)
        f.flavor = None
        inst = instantiateVariableFont(f, {"wght": wght})
        inst.save(d / name)
    shutil.copy(ROOT / "web" / "fonts" / "OFL.txt", d / "OFL.txt")


def art():
    d = OUT / "art"
    d.mkdir(parents=True, exist_ok=True)
    for p in sorted((ROOT / "web" / "art").glob("*.webp")):
        im = Image.open(p).convert("RGBA").resize((ART_W, ART_H), Image.LANCZOS)
        px = bytearray(im.tobytes())
        for i in range(0, len(px), 4):           # premultiply, so the screen blends in one step
            a = px[i + 3]
            if a < 255:
                px[i] = px[i] * a // 255
                px[i + 1] = px[i + 1] * a // 255
                px[i + 2] = px[i + 2] * a // 255
        (d / f"{p.stem}.rgba").write_bytes(b"URGB" + struct.pack("<II", ART_W, ART_H) + bytes(px))


if __name__ == "__main__":
    fonts()
    art()
    print(f"screen assets in {OUT}")
