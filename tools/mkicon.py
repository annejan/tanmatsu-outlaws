#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
"""Draw the app's icons: a marshal's star before a setting sun. Own work, no art of the game.

    mkicon.py metadata      (needs Pillow)
"""
import math
import sys

from PIL import Image, ImageDraw

S = 512


def star(radius, inner, points=5):
    return [(S / 2 + r * math.sin(i * math.pi / points), S / 2 + 14 - r * math.cos(i * math.pi / points))
            for i in range(points * 2) for r in [radius if i % 2 == 0 else inner]]


img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
d = ImageDraw.Draw(img)
mask = Image.new("L", (S, S), 0)
ImageDraw.Draw(mask).rounded_rectangle((4, 4, S - 4, S - 4), radius=84, fill=255)
for y in range(S):  # dusk
    t = y / S
    d.line((0, y, S, y), fill=(int(70 + 160 * t), int(24 + 70 * t), int(52 - 20 * t), 255))
d.ellipse((96, 150, 416, 470), fill=(246, 150, 58, 255))
d.rectangle((0, 390, S, S), fill=(66, 30, 26, 255))
d.polygon([(0, 390), (0, 300), (90, 300), (112, 390)], fill=(66, 30, 26, 255))  # two table mountains
d.polygon([(S, 390), (S, 320), (430, 320), (404, 390)], fill=(66, 30, 26, 255))
d.polygon(star(232, 104), fill=(44, 22, 18, 255))
d.polygon(star(204, 90), fill=(236, 196, 92, 255))
points = star(204, 90)
for i in range(0, 10, 2):  # each point has a dark half
    d.polygon([points[i], points[(i + 1) % 10], (S / 2, S / 2 + 14)], fill=(190, 142, 50, 255))
for i in range(0, 10, 2):
    x, y = points[i]
    d.ellipse((x - 26, y - 26, x + 26, y + 26), fill=(44, 22, 18, 255))
    d.ellipse((x - 18, y - 18, x + 18, y + 18), fill=(236, 196, 92, 255))
out = Image.new("RGBA", (S, S), (0, 0, 0, 0))
out.paste(img, (0, 0), mask)
for n in (16, 32, 64):
    out.resize((n, n), Image.LANCZOS).save(f"{sys.argv[1]}/icon{n}.png", optimize=True)
