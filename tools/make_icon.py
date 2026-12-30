#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Writes release/icon.png, the application's icon: a rev counter with its
needle at the red. 256 x 256, 8-bit RGBA, as NBT Manager's packager asks.
Needs Pillow."""
import math
import pathlib

from PIL import Image, ImageDraw, ImageFilter

OUT = pathlib.Path(__file__).resolve().parent.parent / "release/icon.png"
SCALE = 4  # drawn larger, then reduced: smooth edges
SIZE = 256 * SCALE
RED, WHITE = (255, 69, 58), (245, 248, 252)
TOP, BOTTOM = (66, 84, 110), (20, 27, 38)  # lighter than the lists it stands in
RIM = (150, 168, 194)
CX, CY = 128, 138


def at(*values):
    return tuple(v * SCALE for v in values)


def arc(draw, radius, width, start, end, color):
    draw.arc(at(CX - radius, CY - radius, CX + radius, CY + radius), start, end, fill=color, width=width * SCALE)
    for angle in (start, end):  # round ends
        x = CX + (radius - width / 2) * math.cos(math.radians(angle))
        y = CY + (radius - width / 2) * math.sin(math.radians(angle))
        draw.ellipse(at(x - width / 2, y - width / 2, x + width / 2, y + width / 2), fill=color)


def dial(draw):
    arc(draw, 96, 20, 140, 318, WHITE)
    arc(draw, 96, 20, 337, 400, RED)


def needle(draw):
    angle = math.radians(328)
    ux, uy = math.cos(angle), math.sin(angle)
    px, py = -uy, ux
    draw.polygon([at(CX + px * 8 - ux * 14, CY + py * 8 - uy * 14), at(CX + ux * 80 + px * 2, CY + uy * 80 + py * 2),
                  at(CX + ux * 80 - px * 2, CY + uy * 80 - py * 2), at(CX - px * 8 - ux * 14, CY - py * 8 - uy * 14)],
                 fill=RED)
    draw.ellipse(at(CX - 15, CY - 15, CX + 15, CY + 15), fill=WHITE)


column = Image.new("RGB", (1, SIZE))
for y in range(SIZE):
    column.putpixel((0, y), tuple(int(a + (b - a) * y / SIZE) for a, b in zip(TOP, BOTTOM)))
icon = column.resize((SIZE, SIZE)).convert("RGBA")
for part, glow in ((dial, 0.25), (needle, 0.5)):
    layer = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
    part(ImageDraw.Draw(layer))
    halo = layer.filter(ImageFilter.GaussianBlur(9 * SCALE))
    halo.putalpha(halo.getchannel("A").point(lambda a: int(a * glow)))
    icon.alpha_composite(halo)
    icon.alpha_composite(layer)
mask = Image.new("L", (SIZE, SIZE), 0)
ImageDraw.Draw(mask).rounded_rectangle((0, 0, SIZE - 1, SIZE - 1), 56 * SCALE, fill=255)
ImageDraw.Draw(icon).rounded_rectangle((0, 0, SIZE - 1, SIZE - 1), 56 * SCALE, outline=RIM, width=4 * SCALE)
icon.putalpha(mask)
icon.resize((256, 256), Image.LANCZOS).save(OUT, optimize=True)
