#!/usr/bin/env python3
"""The EasySA App icon: a dark rounded square, a spectrum with one orange peak, "EZ".
Writes easysa.png (1024), easysa.icns (Mac) and easysa.ico (Windows). Needs Pillow."""
import math, os
from PIL import Image, ImageDraw, ImageFilter, ImageFont

S = 1024 * 4                                       # drawn 4x larger, then scaled down: smooth edges
ORANGE = (255, 140, 26)
here = os.path.dirname(os.path.abspath(__file__))


def font(size):
    for f in ("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", "/Library/Fonts/Arial Bold.ttf",
              "C:/Windows/Fonts/arialbd.ttf"):
        if os.path.exists(f):
            return ImageFont.truetype(f, size)
    return ImageFont.load_default()


img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
m = int(S * 0.09)                                  # the margin a Mac icon has
box = (m, m, S - m, S - m)
r = int(S * 0.19)
# a soft shadow
sh = Image.new("RGBA", (S, S), (0, 0, 0, 0))
ImageDraw.Draw(sh).rounded_rectangle((m, m + S // 60, S - m, S - m + S // 60), r, fill=(0, 0, 0, 140))
img = Image.alpha_composite(img, sh.filter(ImageFilter.GaussianBlur(S // 80)))
# the screen: dark, a little lighter at the top
bg = Image.new("RGBA", (S, S), (0, 0, 0, 0))
g = ImageDraw.Draw(bg)
for y in range(m, S - m):
    t = (y - m) / (S - 2 * m)
    c = int(46 - 26 * t)
    g.line([(m, y), (S - m, y)], fill=(c, c, c + 2, 255))
mask = Image.new("L", (S, S), 0)
ImageDraw.Draw(mask).rounded_rectangle(box, r, fill=255)
img.paste(bg, (0, 0), mask)
d = ImageDraw.Draw(img)
# grid
x0, x1 = m + S // 12, S - m - S // 12
y0, y1 = int(S * 0.36), S - m - S // 10
for k in range(5):
    x = x0 + (x1 - x0) * k / 4
    d.line([(x, y0), (x, y1)], fill=(70, 70, 72, 255), width=S // 300)
for k in range(4):
    y = y0 + (y1 - y0) * k / 3
    d.line([(x0, y), (x1, y)], fill=(70, 70, 72, 255), width=S // 300)
# the spectrum: noise, a small peak, a big orange peak
pts = []
n = 400
for i in range(n + 1):
    x = x0 + (x1 - x0) * i / n
    u = i / n
    v = 0.13 + 0.035 * math.sin(i * 1.7) * math.sin(i * 0.37) + 0.02 * math.sin(i * 5.3)
    v = max(v, 0.82 * math.exp(-((u - 0.56) / 0.028) ** 2))
    v = max(v, 0.36 * math.exp(-((u - 0.26) / 0.022) ** 2))
    pts.append((x, y1 - (y1 - y0) * v))
glow = Image.new("RGBA", (S, S), (0, 0, 0, 0))
ImageDraw.Draw(glow).line(pts, fill=ORANGE + (150,), width=S // 45, joint="curve")
img = Image.alpha_composite(img, glow.filter(ImageFilter.GaussianBlur(S // 90)))
d = ImageDraw.Draw(img)
d.line(pts, fill=ORANGE + (255,), width=S // 90, joint="curve")
# a marker on the peak
px, py = pts[int(0.56 * n)]
t = S // 28
d.polygon([(px - t, py - 2.6 * t), (px + t, py - 2.6 * t), (px, py - 0.8 * t)], fill=(255, 255, 255, 255))
# EZ, as on the tinySA's status bar
bx0, by0 = m + S // 12, m + S // 14
f = font(int(S * 0.15))
tw = d.textlength("EZ", font=f)
d.rounded_rectangle((bx0, by0, bx0 + tw + S // 18, by0 + int(S * 0.19)), S // 40, fill=ORANGE + (255,))
d.text((bx0 + S // 36, by0 + int(S * 0.015)), "EZ", font=f, fill=(20, 20, 20, 255))
f2 = font(int(S * 0.075))
d.text((bx0 + tw + S // 11, by0 + int(S * 0.055)), "SA", font=f2, fill=(220, 220, 220, 255))

icon = img.resize((1024, 1024), Image.LANCZOS)
icon.save(os.path.join(here, "easysa.png"))
icon.save(os.path.join(here, "easysa.icns"))
icon.save(os.path.join(here, "easysa.ico"), sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
print("easysa.png, easysa.icns, easysa.ico")
