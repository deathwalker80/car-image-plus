# Emblem of Car Image Plus, in the style of the emblems of NBT Companion, MGU Plus and Entry Plus (from
# deathwalker80/entry-plus src/EntryPlus/Assets/make-logo.py). Usage: python3 make-logo.py Assets/CarImagePlus
import math, sys
from PIL import Image, ImageDraw, ImageFont, ImageFilter, ImageChops

S = 1024
out = sys.argv[1]
img = Image.new("RGBA", (S, S), (0, 0, 0, 0))

def radial(size, inner, outer, center_col, edge_col):
    g = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    px = g.load()
    c = size / 2
    for y in range(size):
        for x in range(size):
            d = math.hypot(x - c, y - c)
            if d <= outer:
                t = min(1.0, max(0.0, (d - inner) / max(1, outer - inner)))
                px[x, y] = tuple(int(center_col[i] + (edge_col[i] - center_col[i]) * t) for i in range(4))
    return g

# chrome ring: vertical metallic gradient masked to a ring
ring = Image.new("RGBA", (S, S))
d = ImageDraw.Draw(ring)
for y in range(S):
    t = y / S
    v = 0.5 + 0.5 * math.cos(t * math.pi * 2.2 + 0.6)
    col = int(120 + 120 * v)
    d.line([(0, y), (S, y)], fill=(col, col, min(255, col + 10), 255))
mask = Image.new("L", (S, S), 0)
md = ImageDraw.Draw(mask)
md.ellipse([16, 16, S - 16, S - 16], fill=255)
md.ellipse([78, 78, S - 78, S - 78], fill=0)
img.paste(ring, (0, 0), mask)
# thin dark lines at ring edges
dd = ImageDraw.Draw(img)
dd.ellipse([16, 16, S - 16, S - 16], outline=(60, 64, 72, 255), width=4)
dd.ellipse([78, 78, S - 78, S - 78], outline=(40, 44, 50, 255), width=6)

# dark inner disc with soft radial light
inner = radial(S, 0, S / 2 - 80, (34, 40, 50, 255), (8, 10, 14, 255))
imask = Image.new("L", (S, S), 0)
ImageDraw.Draw(imask).ellipse([82, 82, S - 82, S - 82], fill=255)
img.paste(inner, (0, 0), imask)

# neon arcs (blue glow)
glow = Image.new("RGBA", (S, S), (0, 0, 0, 0))
gd = ImageDraw.Draw(glow)
gd.arc([150, 150, S - 150, S - 150], start=200, end=255, fill=(30, 170, 255, 255), width=10)
gd.arc([150, 150, S - 150, S - 150], start=285, end=340, fill=(30, 170, 255, 255), width=10)
gd.arc([150, 150, S - 150, S - 150], start=40, end=140, fill=(30, 170, 255, 200), width=6)
blur = glow.filter(ImageFilter.GaussianBlur(14))
img = Image.alpha_composite(img, blur)
img = Image.alpha_composite(img, glow)

# picture pictogram at the top (frame, mountains, sun): what the program changes
pg = Image.new("RGBA", (S, S), (0, 0, 0, 0))
pd = ImageDraw.Draw(pg)
cx, top = S // 2, 148
pd.rounded_rectangle([cx - 78, top, cx + 78, top + 112], 14, outline=(120, 200, 255, 255), width=12)
pd.polygon([(cx - 60, top + 96), (cx - 18, top + 44), (cx + 10, top + 78), (cx + 28, top + 60), (cx + 62, top + 96)], fill=(45, 140, 255, 255))
pd.ellipse([cx + 22, top + 20, cx + 46, top + 44], fill=(120, 200, 255, 255))
img = Image.alpha_composite(img, pg.filter(ImageFilter.GaussianBlur(10)))
img = Image.alpha_composite(img, pg)

def chrome_text(text, font, y, fill_top, fill_bottom, glow_col=None):
    global img
    tmp = Image.new("L", (S, S), 0)
    td = ImageDraw.Draw(tmp)
    w = td.textlength(text, font=font)
    td.text(((S - w) / 2, y), text, font=font, fill=255)
    bbox = tmp.getbbox()
    grad = Image.new("RGBA", (S, S))
    gdd = ImageDraw.Draw(grad)
    y0, y1 = bbox[1], bbox[3]
    for yy in range(S):
        t = min(1, max(0, (yy - y0) / max(1, y1 - y0)))
        mid = abs(t - 0.52) < 0.04
        c = [int(fill_top[i] + (fill_bottom[i] - fill_top[i]) * t) for i in range(3)]
        if mid:
            c = [max(0, x - 70) for x in c]
        gdd.line([(0, yy), (S, yy)], fill=tuple(c) + (255,))
    if glow_col:
        g = Image.new("RGBA", (S, S), glow_col + (0,))
        g.putalpha(tmp.filter(ImageFilter.GaussianBlur(16)))
        img = Image.alpha_composite(img, g)
    shadow = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    sh = Image.new("RGBA", (S, S), (0, 0, 0, 255))
    shadow.paste(sh, (6, 8), tmp)
    img = Image.alpha_composite(img, shadow.filter(ImageFilter.GaussianBlur(4)))
    layer = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    layer.paste(grad, (0, 0), tmp)
    img = Image.alpha_composite(img, layer)
    return bbox

big = ImageFont.truetype("/usr/share/fonts/truetype/google-fonts/Poppins-Bold.ttf", 210)
mid = ImageFont.truetype("/usr/share/fonts/truetype/google-fonts/Poppins-Bold.ttf", 130)
plus = ImageFont.truetype("/usr/share/fonts/truetype/google-fonts/Poppins-Bold.ttf", 80)
chrome_text("CAR", big, 262, (250, 252, 255), (150, 156, 168), (40, 150, 255))
chrome_text("IMAGE", mid, 478, (250, 252, 255), (150, 156, 168), (40, 150, 255))
chrome_text("+  PLUS  +", plus, 628, (90, 200, 255), (20, 120, 240), (30, 150, 255))
# neon underline
ul = Image.new("RGBA", (S, S), (0, 0, 0, 0))
ImageDraw.Draw(ul).line([(300, 765), (S - 300, 765)], fill=(40, 170, 255, 255), width=8)
img = Image.alpha_composite(img, ul.filter(ImageFilter.GaussianBlur(8)))
img = Image.alpha_composite(img, ul)
# code brackets at the bottom like NBT Companion
small = ImageFont.truetype("/usr/share/fonts/truetype/google-fonts/Poppins-Bold.ttf", 70)
chrome_text("</>", small, 790, (90, 200, 255), (30, 130, 240), (30, 150, 255))

final = img.resize((512, 512), Image.LANCZOS)
final.save(out + ".png")
final.save(out + ".ico", sizes=[(16, 16), (20, 20), (24, 24), (32, 32), (40, 40), (48, 48), (64, 64), (128, 128), (256, 256)])
print("ok")
