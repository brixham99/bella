#!/usr/bin/env python3
"""Bakes the HUD/title font atlas: assets/font.bin (Crimson Text SemiBold Italic + Regular, ASCII 32..126)."""
import struct, os
from PIL import Image, ImageFont, ImageDraw
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FD = "/usr/share/fonts/truetype/sand-box/google/Crimson Text/"
W, H, PX = 1024, 1024, 60
faces = [ImageFont.truetype(FD + "CrimsonText-SemiBoldItalic.ttf", PX), ImageFont.truetype(FD + "CrimsonText-SemiBold.ttf", PX)]
atlas = Image.new("L", (W, H), 0); d = ImageDraw.Draw(atlas)
recs = []; x = y = 2; rowh = 0
for f in faces:
    asc, desc = f.getmetrics()
    for c in range(32, 127):
        ch = chr(c)
        l, t, r, b = f.getbbox(ch)
        w, h = max(1, r - l), max(1, b - t)
        adv = f.getlength(ch)
        if x + w + 4 > W: x = 2; y += rowh + 4; rowh = 0
        d.text((x - l, y - t), ch, font=f, fill=255)
        recs.append((x, y, w, h, l, t, int(round(adv * 4))))
        x += w + 4; rowh = max(rowh, h)
    y += rowh + 6; x = 2; rowh = 0
assert y < H, y
with open(os.path.join(ROOT, "assets", "font.bin"), "wb") as fo:
    fo.write(b"HRFT" + struct.pack("<iiiii", W, H, PX, asc, len(recs)))
    for r in recs: fo.write(struct.pack("<7h", *r))
    fo.write(atlas.tobytes())
atlas.crop((0, 0, W, y)).save(os.path.join(ROOT, "assets", "preview_font.png"))
print("font atlas rows used", y, "glyphs", len(recs))
