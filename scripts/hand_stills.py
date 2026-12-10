"""Stills of the real hand for the gallery and the README, cut from the b-roll (which stays
out of git) into assets/hand/ (which is committed, so a clean clone can re-render the gallery).

    python scripts/hand_stills.py

Each still is one frame at a named time, cropped, with the levels lifted (the takes were shot
in a dim room). After the cup is filmed, point SHOTS at the new take and run it again.
"""
from __future__ import annotations

import subprocess
import tempfile
from pathlib import Path

from PIL import Image, ImageEnhance, ImageOps

ROOT = Path(__file__).resolve().parent.parent
BROLL = ROOT / "broll"
OUT = ROOT / "assets" / "hand"

# name: (clip, seconds, crop box in the 1920x1080 frame, output size)
SHOTS = {
    # amputee 3's recording replayed on the Pi, the hand closed (broll/10, Dec 8)
    "replay-closed": ("10-hand-replay-amputee3.mp4", 75.0, (880, 40, 1620, 1040), (740, 1000)),
    # the same run, the hand open: the whole rig in frame
    "replay-open": ("10-hand-replay-amputee3.mp4", 20.0, (150, 40, 1650, 1040), (1500, 1000)),
    # the six grips from config/grips.conf, one per take of broll/06 (Dec 7)
    "grip-open": ("06-hand-six-grips.mp4", 3.0, (620, 260, 1420, 1060), (600, 600)),
    "grip-power": ("06-hand-six-grips.mp4", 10.5, (620, 260, 1420, 1060), (600, 600)),
    "grip-tripod": ("06-hand-six-grips.mp4", 17.5, (620, 260, 1420, 1060), (600, 600)),
    "grip-pinch": ("06-hand-six-grips.mp4", 24.5, (620, 260, 1420, 1060), (600, 600)),
    "grip-lateral": ("06-hand-six-grips.mp4", 29.5, (620, 260, 1420, 1060), (600, 600)),
    "grip-point": ("06-hand-six-grips.mp4", 35.5, (620, 260, 1420, 1060), (600, 600)),
}


def frame(clip: str, t: float) -> Image.Image:
    with tempfile.TemporaryDirectory() as d:
        png = Path(d) / "f.png"
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-ss", str(t), "-i", str(BROLL / clip),
                        "-frames:v", "1", str(png)], check=True)
        return Image.open(png).convert("RGB")


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    for name, (clip, t, box, size) in SHOTS.items():
        im = frame(clip, t).crop(box)
        im = ImageOps.autocontrast(im, cutoff=0.5)
        im = ImageEnhance.Brightness(im).enhance(1.25)
        im = im.resize(size, Image.LANCZOS)
        f = OUT / f"{name}.jpg"
        im.save(f, quality=86, optimize=True, progressive=True)
        print(f"  {f.relative_to(ROOT)}  {im.width}x{im.height}  {f.stat().st_size // 1024} KB  ({clip} at {t} s)")


if __name__ == "__main__":
    main()
