#!/usr/bin/env python3
# Renders media-share.svg's geometry to the Sailfish launcher icon sizes
# (86, 108, 128, 172). No SVG renderer is needed: the shapes are drawn with
# Pillow at 4x and scaled down. Keep in sync with media-share.svg.
import os
import sys
from PIL import Image, ImageDraw

OUT = sys.argv[1] if len(sys.argv) > 1 else "."
SS = 4

def render(size):
    n = size * SS
    k = n / 128.0
    img = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.rounded_rectangle([0, 0, n - 1, n - 1], radius=28 * k, fill=(31, 111, 168, 255))
    w = int(9 * k)
    r = w / 2.0
    paths = [[(30, 48), (92, 48)], [(74, 30), (92, 48), (74, 66)],
             [(98, 82), (36, 82)], [(54, 64), (36, 82), (54, 100)]]
    for p in paths:
        pts = [(x * k, y * k) for x, y in p]
        d.line(pts, fill=(255, 255, 255, 255), width=w, joint="curve")
        for x, y in pts:
            d.ellipse([x - r, y - r, x + r, y + r], fill=(255, 255, 255, 255))
    return img.resize((size, size), Image.LANCZOS)

for s in (86, 108, 128, 172):
    d = os.path.join(OUT, "%dx%d" % (s, s))
    os.makedirs(d, exist_ok=True)
    render(s).save(os.path.join(d, "media-share.png"))
