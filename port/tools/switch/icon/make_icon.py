#!/usr/bin/env python3
"""The port's icon: the wave of PROJECT Marea's logo laid out as a mosaic of glazed tiles at sunset. Drawn from the logo alone
(app/splash/src/logo.png); nothing in it comes from the game or from anyone's toys.

make_icon.py [out.jpg]   256x256, what an NRO and a forwarder take; also writes <out>_1024.png for pages"""
import pathlib
import random
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFilter

HERE = pathlib.Path(__file__).resolve().parent
LOGO = HERE.parents[2] / "app" / "splash" / "src" / "logo.png"
N = 24  # tiles along a side
CELL = 88  # pixels a tile, before the picture is scaled down
S = N * CELL
SKY, HILL, SEA, FOAM = range(4)  # also the height: what stands higher throws a shadow on the rest


def mix(a, b, t):
    t = max(0.0, min(1.0, t))
    return tuple(round(x + (y - x) * t) for x, y in zip(a, b))


def shade(c, f):
    return tuple(max(0, min(255, round(v * f))) for v in c)


def read_logo():
    """Which part of the logo each tile shows, and the sea's own colour there."""
    logo = Image.open(LOGO).convert("RGBA").resize((N * 24, N * 24), Image.LANCZOS)
    kind, sea = {}, {}
    for y in range(N):
        for x in range(N):
            part = logo.crop((x * 24, y * 24, x * 24 + 24, y * 24 + 24)).tobytes()
            px = [tuple(part[i:i + 4]) for i in range(0, len(part), 4)]
            solid = [p[:3] for p in px if p[3] > 128]
            if len(solid) < len(px) * 0.5:  # the logo's round corners
                kind[x, y] = SEA if y > N * 0.75 else SKY
                sea[x, y] = (22, 44, 180)
                continue
            foam = [p for p in solid if min(p) > 185]
            rest = [p for p in solid if min(p) <= 185] or solid
            mean = tuple(sum(p[i] for p in rest) / len(rest) for i in range(3))
            if len(foam) > len(solid) * (0.30 if y < N * 0.2 else 0.42):  # the crescent's thin end stays whole
                kind[x, y] = FOAM
            elif mean[2] > 120:
                kind[x, y] = SEA
            elif mean[2] > 85 and N * 0.6 < y < N * 0.78:
                kind[x, y] = HILL
            else:
                kind[x, y] = SKY
            sea[x, y] = tuple(round(v) for v in mean) if mean[2] > 165 else (24, 58, 190)
    # A tile of the hill or the sky left alone among others is noise of the grid.
    for (x, y), k in list(kind.items()):
        near = [kind.get((x + a, y + b), k) for a, b in ((1, 0), (-1, 0), (0, 1), (0, -1))]
        if k in (SKY, HILL) and y > N * 0.6 and near.count(k) - (x in (0, N - 1)) - (y in (0, N - 1)) < 1:
            kind[x, y] = SEA
    return kind, sea


def colour(kind, sea, x, y):
    if kind == SKY:
        return mix((255, 201, 60), (255, 92, 72), y / (N * 0.80))
    if kind == HILL:
        return (122, 44, 98)
    if kind == FOAM:
        return (250, 251, 255)
    r, g, b = sea
    return shade((r * 0.9, g * 1.05 + 10, min(255, b * 1.08 + 12)), 1.0)


def draw():
    kind, sea = read_logo()
    rnd = random.Random(5)
    img = Image.new("RGB", (S, S), (60, 20, 40))
    for level in (SKY, HILL, SEA, FOAM):
        cells = [c for c in kind if kind[c] == level]
        if level != SKY:  # its shadow on what lies lower
            mask = Image.new("L", (S, S), 0)
            m = ImageDraw.Draw(mask)
            for x, y in cells:
                m.rectangle([x * CELL, y * CELL, (x + 1) * CELL, (y + 1) * CELL], fill=170)
            off = round(CELL * 0.26)
            mask = ImageChops.offset(mask, off, off).filter(ImageFilter.GaussianBlur(CELL * 0.14))
            img.paste((38, 8, 40), (0, 0), mask)
        d = ImageDraw.Draw(img)
        for y in range(N):
            x = 0
            while x < N:
                if kind[x, y] != level:
                    x += 1
                    continue
                run = 1  # a tile of one or two cells
                while run < rnd.choice((1, 1, 1, 2)) and x + run < N and kind[x + run, y] == level:
                    run += 1
                c = shade(colour(level, sea[x + run // 2, y], x, y), rnd.uniform(0.965, 1.03))
                x0, y0, x1, y1 = x * CELL, y * CELL, (x + run) * CELL - 1, (y + 1) * CELL - 1
                g = max(1, CELL // 30)  # the joint
                d.rectangle([x0, y0, x1, y1], fill=shade(c, 0.60))
                e = CELL // 12  # a bevelled edge, lit from the upper left
                for i in range(e):
                    t = i / e
                    box = [x0 + g + i, y0 + g + i, x1 - g - i, y1 - g - i]
                    d.line([(box[0], box[3]), (box[0], box[1]), (box[2], box[1])], fill=mix(mix(c, (255, 255, 255), 0.45), c, t))
                    d.line([(box[0], box[3]), (box[2], box[3]), (box[2], box[1])], fill=mix(shade(c, 0.74), c, t))
                x2, y2, x3, y3 = x0 + g + e, y0 + g + e, x1 - g - e, y1 - g - e
                for y4 in range(y2, y3 + 1):  # glazed: a little lighter at the top
                    d.line([(x2, y4), (x3, y4)], fill=mix(mix(c, (255, 255, 255), 0.10), c, (y4 - y2) / max(1, y3 - y2)))
                x += run
    return img.resize((1024, 1024), Image.LANCZOS)


if __name__ == "__main__":
    out = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else HERE / "legomovie_icon.jpg")
    large = draw()
    large.save(out.with_name(out.stem + "_1024.png"), optimize=True)
    # Baseline JPEG without metadata: what HOME and the launchers read.
    large.resize((256, 256), Image.LANCZOS).save(out, quality=95, subsampling=0, progressive=False)
    print(out, out.stat().st_size, "bytes")
