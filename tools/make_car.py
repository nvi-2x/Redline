#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Writes src/car_image.c: cars from above, nose up, without badges: a two-seat
coupe in the proportions of a GR Supra (4379 x 1854 mm), a plain hatchback,
coupe, sedan, wagon and SUV, and a sedan in those of a BMW M550i xDrive (G30,
4962 x 1868 mm); and a tyre, also a wider one; in two sizes. The screen lays the
tyres and the drivetrain over them (widgets.cpp, CarView). Needs Pillow.

    tools/make_car.py [preview.png]
"""
from pathlib import Path
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFilter

ROOT = Path(__file__).resolve().parents[1]
W, H, S = 200, 440, 6  # units of about a centimetre with room around, times S


def curve(points, steps=14):
    """A closed Catmull-Rom curve through `points`."""
    n, out = len(points), []
    for i in range(n):
        p0, p1, p2, p3 = (points[(i + k - 1) % n] for k in range(4))
        for s in range(steps):
            t = s / steps
            out.append(tuple(S * 0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t
                                        + (3 * b - a - 3 * c + d) * t ** 3)
                             for a, b, c, d in zip(p0, p1, p2, p3)))
    return out


def mirrored(right):
    """The whole outline from its right half, (distance from the middle, y) going down."""
    return [(100 + x, y) for x, y in right] + [(100 - x, y) for x, y in reversed(right)]


BODY_OPACITY = 32  # %
BODY = [(14, 7), (46, 11), (70, 24), (82, 48), (88, 78), (88, 108), (81, 138), (77, 178), (77, 222),
        (81, 258), (90, 292), (92, 326), (88, 362), (80, 396), (62, 416), (22, 423)]
GLASS = [(16, 150), (50, 158), (65, 176), (65, 216), (62, 262), (52, 312), (38, 344), (14, 352)]
ROOF = [(14, 196), (42, 200), (51, 212), (50, 250), (45, 280), (14, 288)]


# The other bodies: outline, glass, roof (right halves), the axles' y, the
# tyres' distance from the middle. Lengths fill the picture, so that a longer
# car is drawn smaller.
PLAIN = {
    "hatch": dict(
        body=[(16, 9), (48, 13), (70, 26), (80, 50), (84, 84), (84, 134), (82, 190), (82, 250), (84, 300), (85, 345),
              (82, 388), (72, 412), (48, 421), (16, 423)],
        glass=[(16, 136), (50, 145), (66, 164), (69, 200), (69, 330), (64, 372), (52, 390), (16, 394)],
        roof=[(14, 184), (48, 188), (57, 202), (58, 330), (51, 348), (14, 352)],
        rails=[], tail=None, front=82, rear=342, side=76),
    "coupe": dict(
        body=[(16, 8), (48, 12), (68, 25), (77, 48), (81, 80), (81, 128), (77, 180), (77, 236), (81, 286), (83, 330),
              (79, 380), (68, 409), (46, 420), (16, 423)],
        glass=[(16, 142), (50, 151), (64, 172), (65, 214), (64, 272), (56, 320), (42, 344), (16, 350)],
        roof=[(14, 192), (45, 196), (54, 210), (53, 262), (44, 284), (14, 290)],
        rails=[], tail=388, front=78, rear=331, side=74),
    "sedan": dict(
        body=[(16, 8), (47, 11), (67, 23), (77, 46), (81, 80), (81, 130), (79, 180), (79, 240), (81, 290), (82, 330),
              (79, 382), (69, 410), (48, 420), (16, 423)],
        glass=[(16, 136), (50, 145), (64, 164), (66, 200), (66, 286), (61, 322), (48, 342), (16, 348)],
        roof=[(14, 184), (47, 188), (56, 202), (56, 284), (49, 300), (14, 305)],
        rails=[], tail=390, front=77, rear=330, side=74),
    "wagon": dict(
        body=[(16, 8), (47, 11), (67, 23), (77, 46), (81, 80), (81, 130), (79, 180), (79, 240), (81, 290), (82, 330),
              (81, 384), (74, 412), (50, 421), (16, 423)],
        glass=[(16, 136), (50, 145), (64, 164), (66, 200), (67, 340), (65, 384), (54, 402), (16, 405)],
        roof=[(14, 184), (47, 188), (56, 202), (57, 350), (51, 372), (14, 376)],
        rails=[(60, 196), (61, 280), (61, 366)], tail=None, front=77, rear=330, side=74),
    "suv": dict(
        body=[(18, 8), (54, 11), (74, 24), (83, 48), (86, 80), (86, 134), (84, 190), (84, 250), (86, 300), (87, 340),
              (86, 388), (78, 413), (54, 421), (18, 423)],
        glass=[(18, 132), (54, 140), (69, 158), (71, 194), (72, 340), (69, 384), (58, 400), (18, 403)],
        roof=[(16, 178), (51, 182), (60, 196), (61, 350), (55, 370), (16, 374)],
        rails=[(65, 190), (66, 280), (66, 362)], tail=None, front=81, rear=336, side=78),
}


def finish(image, mask, lamps):
    """See-through, but for its `lamps` and a thin light edge against the dark page."""
    alpha = ImageChops.lighter(mask, image.getchannel("A"))
    image.putalpha(alpha.point(lambda v: v * BODY_OPACITY // 100))
    for points, fill in lamps:
        both(ImageDraw.Draw(image), points, fill=fill)
    inner = mask.filter(ImageFilter.MinFilter(2 * S + 1))
    edge = ImageChops.subtract(mask, inner)
    image.paste(Image.new("RGBA", image.size, (120, 156, 200, 255)), (0, 0), edge.point(lambda v: v * 7 // 10))
    return image


def painted(body, half):
    """The body's paint: lit along the middle, darker to the sides."""
    size = (W * S, H * S)
    image = Image.new("RGBA", size)
    mask = Image.new("L", size)
    ImageDraw.Draw(mask).polygon(curve(mirrored(body)), fill=255)
    row = Image.new("L", (W, 1))
    row.putdata([int(38 + 34 * max(0.0, 1 - (abs(x - 100) / half) ** 2.2)
                     + 26 * max(0.0, 1 - abs(abs(x - 100) - half * 0.674) / 16)) for x in range(W)])
    shade = row.resize(size, Image.BILINEAR)
    image.paste(Image.merge("RGB", [shade.point(lambda v, k=k: int(v * k)) for k in (0.62, 1.0, 1.42)]), (0, 0), mask)
    return image, mask


def both(d, points, fill=None, line=None, width=1):
    """`points` on the right side and mirrored on the left."""
    for side in (1, -1):
        p = [((100 + side * x) * S, y * S) for x, y in points]
        if fill:
            d.polygon(p, fill=fill)
        if line:
            d.line(p, fill=line, width=int(width * S), joint="curve")


WHITE, RED = (228, 238, 250, 255), (255, 58, 48, 255)


def supra():
    image, mask = painted(BODY, 92)
    d = ImageDraw.Draw(image)
    both(d, [(30, 40), (24, 90), (27, 146)], line=(24, 38, 56, 255), width=1.6)      # bonnet creases
    both(d, [(62, 58), (68, 92), (62, 138)], line=(22, 34, 50, 255), width=1.6)      # its edges
    both(d, [(66, 100), (78, 104), (76, 116), (66, 112)], fill=(18, 21, 26, 255))    # vents
    d.polygon([((100 + x) * S, y * S) for x, y in ((-24, 10), (24, 10), (18, 17), (-18, 17))],
              fill=(14, 16, 20, 255))                                                # the middle intake
    d.polygon(curve(mirrored(GLASS)), fill=(9, 13, 19, 255))
    d.polygon(curve(mirrored(ROOF)), fill=(29, 42, 59, 255))
    both(d, [(16, 200), (19, 242), (15, 284)], line=(48, 67, 91, 255), width=2.5)  # the double bubble
    both(d, [(0, 199), (0, 286)], line=(22, 32, 46, 255), width=6)
    both(d, [(80, 186), (67, 184)], line=(18, 27, 40, 255), width=1.4)                # doors
    both(d, [(80, 270), (64, 266)], line=(18, 27, 40, 255), width=1.4)
    both(d, [(76, 173), (94, 180), (97, 188), (78, 185)], fill=(52, 76, 106, 255))  # mirrors
    both(d, [(0, 392), (44, 389), (72, 378)], line=(20, 30, 44, 255), width=2.4)      # the tail's lip
    both(d, [(28, 420), (40, 419), (40, 424), (28, 425)], fill=(150, 158, 170, 255))  # exhausts
    return finish(image, mask, (
        ([(48, 17), (68, 30), (79, 52), (72, 54), (60, 36), (46, 24)], WHITE),
        ([(38, 409), (60, 405), (78, 390), (81, 381), (72, 392), (56, 399), (38, 402)], RED)))


def plain(c):
    """One of PLAIN: no maker's own lines."""
    half = max(x for x, _ in c["body"])
    image, mask = painted(c["body"], half)
    d = ImageDraw.Draw(image)
    crease = (24, 38, 56, 255)
    both(d, [(34, 34), (40, 84), (46, 134)], line=crease, width=1.6)                    # bonnet
    both(d, [(half - 13, 56), (half - 11, 96), (half - 17, 140)], line=crease, width=1.6)
    d.polygon([((100 + x) * S, y * S) for x, y in ((-34, 11), (34, 11), (28, 18), (-28, 18))], fill=(14, 16, 20, 255))
    d.polygon(curve(mirrored(c["glass"])), fill=(9, 13, 19, 255))
    d.polygon(curve(mirrored(c["roof"])), fill=(29, 42, 59, 255))
    if c["rails"]:
        both(d, c["rails"], line=(70, 92, 120, 255), width=2.2)
    long = c["roof"][-1][1] - c["roof"][0][1]
    for part in ((0.5,) if long < 110 else (0.42, 0.86)):                               # doors
        y = c["roof"][0][1] + long * part
        both(d, [(half - 3, y + 4), (half - 17, y)], line=(18, 27, 40, 255), width=1.4)
    y = c["glass"][0][1] + 30
    both(d, [(half - 7, y), (half + 9, y + 7), (half + 11, y + 15), (half - 5, y + 11)], fill=(52, 76, 106, 255))
    if c["tail"]:
        both(d, [(0, c["tail"] + 6), (44, c["tail"] + 3), (half - 12, c["tail"] - 6)], line=(20, 30, 44, 255), width=2.2)
    return finish(image, mask, (
        ([(46, 15), (half - 17, 25), (half - 6, 48), (half - 12, 48), (half - 23, 33), (45, 22)], WHITE),
        ([(42, 417), (half - 14, 410), (half - 4, 390), (half - 9, 388), (half - 20, 402), (42, 409)], RED)))


# The M550i xDrive of the G30, to BMW's data sheet: 4962 mm fill the picture's
# 416 units, so 1868 mm are 157, the wheelbase of 2975 mm 249 and the track of
# 1600 mm 134. The overhangs and the lines are drawn by eye.
M550I = dict(
    body=[(14, 7), (40, 10), (58, 18), (70, 34), (76, 58), (78, 88), (77, 132), (75, 182), (75, 236), (78, 288), (78, 334),
          (75, 376), (67, 404), (48, 418), (14, 423)],
    glass=[(14, 133), (44, 140), (59, 157), (63, 196), (63, 284), (58, 321), (46, 348), (14, 355)],
    roof=[(14, 186), (43, 190), (53, 204), (53, 281), (46, 300), (14, 306)],
    front=80, rear=329, side=67)


def m550i():
    c = M550I
    image, mask = painted(c["body"], 78)
    d = ImageDraw.Draw(image)
    crease, gap = (24, 38, 56, 255), (18, 27, 40, 255)
    both(d, [(20, 20), (27, 66), (36, 130)], line=crease, width=1.8)                     # the bonnet's four creases
    both(d, [(47, 24), (52, 78), (57, 136)], line=crease, width=1.8)
    d.polygon([((100 + x) * S, y * S) for x, y in ((-30, 9), (30, 9), (25, 17), (-25, 17))], fill=(14, 16, 20, 255))
    d.polygon(curve(mirrored(c["glass"])), fill=(9, 13, 19, 255))
    d.polygon(curve(mirrored(c["roof"])), fill=(29, 42, 59, 255))
    d.rounded_rectangle((62 * S, 200 * S, 138 * S, 240 * S), 6 * S, fill=(11, 16, 23, 255), outline=(48, 67, 91, 255), width=S)
    d.polygon([((100 + x) * S, y * S) for x, y in ((-2, 284), (2, 284), (3, 300), (-3, 300))], fill=(70, 92, 120, 255))
    both(d, [(56, 162), (61, 200), (61, 284), (54, 324)], line=(70, 92, 120, 255), width=1.4)  # the windows' trim
    for y in (232, 302):                                                                 # two doors on each side
        both(d, [(75, y + 4), (62, y)], line=gap, width=1.6)
    both(d, [(0, 366), (48, 363), (64, 352)], line=crease, width=1.8)                     # the boot's lid
    both(d, [(0, 404), (40, 401), (61, 392)], line=(6, 9, 13, 255), width=4)              # its spoiler
    return finish(image, mask, (
        ([(70, 163), (87, 170), (89, 179), (74, 175)], (128, 138, 152, 255)),             # grey mirror caps
        ([(40, 420), (57, 415), (57, 421), (41, 425)], (150, 158, 170, 255)),             # an exhaust on each side
        ([(34, 12), (56, 18), (69, 35), (74, 55), (68, 53), (61, 36), (50, 24), (34, 18)], WHITE),
        ([(32, 417), (57, 411), (71, 395), (76, 366), (71, 368), (65, 391), (53, 403), (32, 409)], RED)))


def tyre():
    """20 x 64 units: a dark tyre with its tread."""
    w, h = 20 * S, 64 * S
    image = Image.new("RGBA", (w, h))
    mask = Image.new("L", (w, h))
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, w - 1, h - 1), 5 * S, fill=255)
    d = ImageDraw.Draw(image)
    d.rectangle((0, 0, w, h), fill=(128, 140, 158, 255))
    for y in range(-8, 72, 6):  # the tread's grooves, in a V
        d.line([(0, (y + 5) * S), (w / 2, y * S), (w, (y + 5) * S)], fill=(38, 44, 53, 255), width=2 * S)
    for x in (6.5, 13.5):
        d.line([(x * S, 0), (x * S, h)], fill=(38, 44, 53, 255), width=int(1.6 * S))
    image.putalpha(mask)
    return image


def source(name, image):
    pixels = image.convert("RGBA").tobytes()
    data = bytearray(len(pixels))
    data[0::4], data[1::4], data[2::4], data[3::4] = pixels[2::4], pixels[1::4], pixels[0::4], pixels[3::4]
    rows = [",".join(map(str, data[i:i + 40])) for i in range(0, len(data), 40)]
    w, h = image.size
    return (f"static const LV_ATTRIBUTE_MEM_ALIGN uint8_t {name}_pixels[] = {{\n" + ",\n".join(rows) + "};\n\n"
            f"const lv_image_dsc_t {name} = {{\n    .header = {{.magic = LV_IMAGE_HEADER_MAGIC, "
            f".cf = LV_COLOR_FORMAT_ARGB8888, .w = {w}, .h = {h}, .stride = {w * 4}}},\n"
            f"    .data_size = sizeof({name}_pixels),\n    .data = {name}_pixels,\n}};\n")


wheel = tyre()
cars = [("supra", supra(), (96, 339, 82.5))]
cars += [(name, plain(c), (c["front"], c["rear"], c["side"])) for name, c in PLAIN.items()]
cars += [("m550i", m550i(), (M550I["front"], M550I["rear"], M550I["side"]))]
WIDE_REAR = {"m550i"}  # 275 mm behind, 245 in front
sizes = (("large", 132, 290, 14, 16, 43), ("small", 91, 200, 10, 11, 30))
if len(sys.argv) > 1:
    sheet = Image.new("RGB", (W * len(cars), H), (13, 16, 20))
    for i, (_, full, _) in enumerate(cars):
        small = full.resize((W, H), Image.LANCZOS)
        sheet.paste(small, (W * i, 0), small)
    sheet.save(sys.argv[1])
text = ("/* SPDX-License-Identifier: MPL-2.0\n * Generated by tools/make_car.py: do not edit. */\n"
        '#include "car_shape.h"\n')
for size, w, h, tyre_w, wide_w, tyre_h in sizes:
    text += "\n" + source(f"tyre_image_{size}", wheel.resize((tyre_w, tyre_h), Image.LANCZOS))
    text += "\nstatic " + source(f"tyre_wide_{size}", wheel.resize((wide_w, tyre_h), Image.LANCZOS)).replace(
        "\nconst lv_image_dsc_t", "\nstatic const lv_image_dsc_t")
    for name, full, _ in cars:
        text += "\nstatic " + source(f"{name}_{size}", full.resize((w, h), Image.LANCZOS)).replace(
            "\nconst lv_image_dsc_t", "\nstatic const lv_image_dsc_t").replace("static static", "static")
text += "\nconst struct car_shape car_shapes[] = {\n" + "".join(
    f"    {{&{name}_large, &{name}_small, &{'tyre_wide' if name in WIDE_REAR else 'tyre_image'}_large, "
    f"&{'tyre_wide' if name in WIDE_REAR else 'tyre_image'}_small, {front}.0f, {rear}.0f, {float(side)}f}},\n"
    for name, _, (front, rear, side) in cars) + "};\n"
(ROOT / "src/car_image.c").write_text(text.replace("static static", "static"), encoding="utf-8", newline="\n")
print(f"car_image.c: {len(text)} bytes")
