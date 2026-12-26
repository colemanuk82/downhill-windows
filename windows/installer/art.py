#!/usr/bin/env python3
"""Draws the setup's two pictures (our own: sky, mountain, snow and a track). python3 art.py, then commit the .bmp files."""
import os, random
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))


def scene(w, h, s=4):
    W, H = w * s, h * s
    im = Image.new("RGB", (W, H))
    d = ImageDraw.Draw(im)
    for y in range(H):
        t = y / H
        d.line([(0, y), (W, y)], fill=(int(10 + 50 * t), int(18 + 110 * t), int(40 + 170 * t)))
    d.polygon([(0, H * .62), (W * .30, H * .36), (W * .52, H * .54), (W * .72, H * .24), (W, H * .50), (W, H), (0, H)], fill=(120, 160, 205))
    d.polygon([(W * .72, H * .24), (W * .60, H * .39), (W * .69, H * .36), (W * .75, H * .42), (W * .84, H * .36)], fill=(245, 250, 255))
    d.polygon([(0, H * .72), (W * .45, H * .58), (W, H * .76), (W, H), (0, H)], fill=(232, 242, 252))
    pts = [(W * x, H * y) for x, y in ((.46, .585), (.60, .66), (.34, .74), (.66, .84), (.30, .94), (.42, 1.02))]
    d.line(pts, fill=(150, 190, 230), width=int(W * .035), joint="curve")
    d.line(pts[:3], fill=(255, 41, 122), width=int(W * .012), joint="curve")
    random.seed(7)
    for _ in range(int(w * h / 180)):
        x, y, r = random.uniform(0, W), random.uniform(0, H * .7), random.uniform(.3, 1.2) * s
        d.ellipse([x - r, y - r, x + r, y + r], fill=(235, 244, 255))
    return im.resize((w, h), Image.LANCZOS)


scene(164, 314).save(os.path.join(HERE, "side.bmp"))
scene(150, 57).save(os.path.join(HERE, "head.bmp"))
