"""Sirenz artwork that is not part of the rendered panel: the preview's font and the Sounds mode tile's background,
cut from our own render of the stack. The panel itself is tools/panel_paint.py + tools/render_plates.py.
"""
from functools import lru_cache
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

import panel_geom as G

HERE = Path(__file__).resolve().parent


@lru_cache(None)
def font(size, kind="semi"):
    name = {"semi": "BarlowSemiCondensed-SemiBold.ttf", "medium": "BarlowSemiCondensed-Medium.ttf",
            "black": "TitilliumWeb-Black.ttf", "bold": "TitilliumWeb-Bold.ttf"}[kind]
    return ImageFont.truetype(str(HERE / "fonts" / name), size)


def tile_art(w=1080, h=440):
    """Background for the Sounds mode tile: our baked speaker cone on bright green, sound going out in rings,
    the lit SIREN and SHOT keys at its sides."""
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    r = np.hypot(xx - w / 2.0, yy - h / 2.0)
    t = np.clip(r / (w * 0.55), 0, 1)[..., None]
    rgb = np.array((70, 190, 122), np.float32) * (1 - t) + np.array((24, 76, 52), np.float32) * t
    for k, rad in enumerate((188, 262, 350, 450)):
        rgb += np.exp(-((r - rad) / 9.0) ** 2)[..., None] * (1 - k * 0.2) * np.array((110, 90, 30), np.float32)
    im = Image.fromarray(np.clip(rgb, 0, 255).astype("u1")).convert("RGBA")
    plate = Image.open(HERE / "chassis/plate_play_lit.png").convert("RGB")

    def cut(cx, cy, radius, size, at):
        box = plate.crop((cx - radius, cy - radius, cx + radius, cy + radius)).resize((size, size), Image.LANCZOS).convert("RGBA")
        mask = Image.new("L", (size * 4, size * 4))
        ImageDraw.Draw(mask).ellipse([4, 4, size * 4 - 4, size * 4 - 4], fill=255)
        box.putalpha(mask.resize((size, size), Image.LANCZOS))
        im.alpha_composite(box, (at[0] - size // 2, at[1] - size // 2))

    cut(G.CONE_C[0], G.CONE_C[1], G.CONE_R + 6, 300, (w // 2, h // 2))
    for b, x in ((G.BUTTONS[0], 150), (G.BUTTONS[1], w - 150)):
        cut(b["c"][0], b["c"][1] - 2, G.BUTTON_R + 9, 190, (x, h // 2))
    return im.convert("RGB")
