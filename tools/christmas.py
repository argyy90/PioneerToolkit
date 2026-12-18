"""Draws the Christmas look of the menu (1 Dec - 15 Jan) into Resources/Icons/xmas_*.png and embeds them into
Source/PioneerToolkit/Private/UI/PTIconData.h (replacing older xmas_ entries), same way as tools/iris.py.
    xmas_tree      tree with snow, star and baubles (stands on the window's top edge, lights twinkle on it in code)
    xmas_snowman   snowman with hat and scarf (stands on the window's top edge)
    xmas_icon      small flat tree for the on/off button next to the language flag
    xmas_dot       hard round dot (far snowflakes, light bulbs; white, tinted in code)
    xmas_flake0-2  six-armed snow crystals (near snowflakes, rotated in code; white, tinted in code)
The light spots on the tree (XMAS_TREE_LIGHTS) must match TreeLights in UI/SPTChristmas.cpp.
    python tools/christmas.py
"""
import io, os, re, math, random
from PIL import Image, ImageDraw, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S = 4  # drawn 4x bigger, scaled down (smooth edges)

GREEN = (34, 120, 62)
GREEN_DARK = (20, 82, 44)
GREEN_LIGHT = (52, 150, 80)
SNOW = (240, 246, 255)
SNOW_SHADE = (196, 212, 236)
GOLD = (255, 200, 60)
TRUNK = (110, 70, 40)

def blob_line(d, pts, r, color):
    for (x, y) in pts:
        d.ellipse([x - r, y - r, x + r, y + r], fill=color)

def star(d, cx, cy, r, color, rot=-90):
    pts = []
    for i in range(10):
        a = math.radians(rot + i * 36)
        rr = r if i % 2 == 0 else r * 0.45
        pts.append((cx + rr * math.cos(a), cy + rr * math.sin(a)))
    d.polygon(pts, fill=color)

def tree():
    W, H = 96, 128
    w, h = W * S, H * S
    img = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    cx = w / 2
    # trunk + snow pile at the foot
    d.rectangle([cx - w * 0.07, h * 0.80, cx + w * 0.07, h * 0.95], fill=TRUNK)
    d.ellipse([cx - w * 0.36, h * 0.905, cx + w * 0.36, h * 1.04], fill=SNOW_SHADE)
    d.ellipse([cx - w * 0.33, h * 0.915, cx + w * 0.30, h * 1.02], fill=SNOW)
    # three tiers, bottom first (top, bottom y, half width)
    tiers = [(0.36, 0.84, 0.47), (0.22, 0.64, 0.37), (0.08, 0.44, 0.27)]
    for (t, b, hw) in tiers:
        top, bot, half = h * t, h * b, w * hw
        # scalloped bottom edge
        n = 5
        pts = [(cx, top)]
        pts.append((cx + half, bot))
        for i in range(n * 4, -1, -1):
            x = cx - half + 2 * half * i / (n * 4)
            y = bot + math.sin(math.pi * (i % 4) / 4) * h * 0.018
            pts.append((x, y))
        pts.append((cx - half, bot))
        d.polygon(pts, fill=GREEN)
        # darker right half for some depth
        d.polygon([(cx, top), (cx + half, bot), (cx + half * 0.15, bot)], fill=GREEN_DARK)
        # light left edge
        d.line([(cx, top), (cx - half, bot)], fill=GREEN_LIGHT, width=int(S * 1.5))
        # snow on the upper edges, more on the left (light side)
        pl = [(cx + (-half) * k, top + (bot - top) * k) for k in [i / 14 for i in range(1, 12)]]
        blob_line(d, pl, S * 2.6, SNOW)
        pr = [(cx + half * k, top + (bot - top) * k) for k in [i / 14 for i in range(1, 9)]]
        blob_line(d, pr, S * 1.9, SNOW_SHADE)
        # snow lying on the tier below the edge
        d.ellipse([cx - half * 0.95, bot - S * 2.5, cx - half * 0.35, bot + S * 1.8], fill=SNOW)
        d.ellipse([cx + half * 0.30, bot - S * 2.0, cx + half * 0.85, bot + S * 1.4], fill=SNOW_SHADE)
    # baubles (the twinkling lights are drawn in code on top)
    for (fx, fy, c) in [(0.40, 0.33, (210, 40, 50)), (0.60, 0.40, GOLD), (0.33, 0.55, (60, 110, 220)),
                        (0.62, 0.60, (210, 40, 50)), (0.48, 0.70, GOLD), (0.26, 0.77, (210, 40, 50)), (0.72, 0.78, (60, 110, 220))]:
        r = S * 3.2
        d.ellipse([w * fx - r, h * fy - r, w * fx + r, h * fy + r], fill=c)
        d.ellipse([w * fx - r * 0.55, h * fy - r * 0.6, w * fx - r * 0.05, h * fy - r * 0.1], fill=(255, 255, 255, 150))
    # star with a soft glow
    glow = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    ImageDraw.Draw(glow).ellipse([cx - S * 13, h * 0.075 - S * 13, cx + S * 13, h * 0.075 + S * 13], fill=(255, 220, 120, 110))
    img = Image.alpha_composite(glow.filter(ImageFilter.GaussianBlur(S * 5)), img)
    d = ImageDraw.Draw(img)
    star(d, cx, h * 0.075, S * 9, GOLD)
    star(d, cx, h * 0.075, S * 4.5, (255, 240, 170))
    return img.resize((W, H), Image.LANCZOS)

def snowman():
    W, H = 72, 96
    w, h = W * S, H * S
    img = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    cx = w / 2
    def ball(cy, r):
        d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=SNOW_SHADE)
        d.ellipse([cx - r, cy - r, cx + r * 0.86, cy + r * 0.9], fill=SNOW)
    # stick arms behind the body
    d.line([(cx - w * 0.16, h * 0.55), (cx - w * 0.44, h * 0.40)], fill=TRUNK, width=S * 2)
    d.line([(cx - w * 0.36, h * 0.445), (cx - w * 0.42, h * 0.33)], fill=TRUNK, width=S * 2)
    d.line([(cx + w * 0.16, h * 0.55), (cx + w * 0.45, h * 0.44)], fill=TRUNK, width=S * 2)
    d.line([(cx + w * 0.37, h * 0.47), (cx + w * 0.44, h * 0.37)], fill=TRUNK, width=S * 2)
    ball(h * 0.80, w * 0.30)
    ball(h * 0.54, w * 0.22)
    ball(h * 0.33, w * 0.16)
    # scarf
    d.rounded_rectangle([cx - w * 0.17, h * 0.415, cx + w * 0.17, h * 0.455], radius=S * 3, fill=(200, 35, 45))
    d.rounded_rectangle([cx + w * 0.04, h * 0.43, cx + w * 0.12, h * 0.56], radius=S * 2, fill=(170, 25, 35))
    # hat
    d.rectangle([cx - w * 0.19, h * 0.195, cx + w * 0.19, h * 0.22], fill=(30, 30, 36))
    d.rectangle([cx - w * 0.12, h * 0.05, cx + w * 0.12, h * 0.205], fill=(30, 30, 36))
    d.rectangle([cx - w * 0.12, h * 0.16, cx + w * 0.12, h * 0.185], fill=(200, 35, 45))
    # face: coal eyes, carrot nose, smile
    for ex in (-0.06, 0.06):
        d.ellipse([cx + w * ex - S * 2, h * 0.29 - S * 2, cx + w * ex + S * 2, h * 0.29 + S * 2], fill=(25, 25, 30))
    d.polygon([(cx - S, h * 0.325), (cx + w * 0.16, h * 0.34), (cx - S, h * 0.355)], fill=(245, 130, 30))
    for i in range(5):
        a = math.radians(30 + i * 30)
        x, y = cx + math.cos(a) * w * 0.08, h * 0.35 + math.sin(a) * w * 0.05
        d.ellipse([x - S * 1.1, y - S * 1.1, x + S * 1.1, y + S * 1.1], fill=(25, 25, 30))
    # buttons
    for by in (0.51, 0.58, 0.72):
        d.ellipse([cx - S * 2.2, h * by - S * 2.2, cx + S * 2.2, h * by + S * 2.2], fill=(25, 25, 30))
    return img.resize((W, H), Image.LANCZOS)

def icon():
    n = 64
    w = n * S
    img = Image.new('RGBA', (w, w), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    cx = w / 2
    d.rectangle([cx - w * 0.07, w * 0.80, cx + w * 0.07, w * 0.95], fill=TRUNK)
    for (t, b, hw) in [(0.40, 0.84, 0.40), (0.24, 0.64, 0.31), (0.10, 0.45, 0.22)]:
        d.polygon([(cx, w * t), (cx + w * hw, w * b), (cx - w * hw, w * b)], fill=(46, 160, 80))
    for (fx, fy, c) in [(0.42, 0.40, (230, 50, 60)), (0.58, 0.56, GOLD), (0.38, 0.74, (80, 140, 255)), (0.64, 0.76, (230, 50, 60))]:
        r = w * 0.045
        d.ellipse([w * fx - r, w * fy - r, w * fx + r, w * fy + r], fill=c)
    star(d, cx, w * 0.11, w * 0.11, GOLD)
    return img.resize((n, n), Image.LANCZOS)

def dot():
    n = 32
    w = n * S
    img = Image.new('RGBA', (w, w), (0, 0, 0, 0))
    ImageDraw.Draw(img).ellipse([S, S, w - S, w - S], fill=(255, 255, 255, 255))
    return img.resize((n, n), Image.LANCZOS)

def flake(variant):
    n = 64
    w = n * S
    img = Image.new('RGBA', (w, w), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    c = w / 2
    R = w * 0.46
    lw = int(S * (3.2 if variant != 1 else 2.6))
    for k in range(6):
        a = math.radians(k * 60 - 90)
        ux, uy = math.cos(a), math.sin(a)
        d.line([(c, c), (c + ux * R, c + uy * R)], fill='white', width=lw)
        # side branches: (position along the arm, length, angle)
        branches = {0: [(0.45, 0.32, 50), (0.72, 0.22, 50)],
                    1: [(0.30, 0.20, 60), (0.52, 0.30, 60), (0.75, 0.18, 60)],
                    2: [(0.58, 0.36, 40)]}[variant]
        for (pos, ln, ang) in branches:
            bx, by = c + ux * R * pos, c + uy * R * pos
            for sgn in (-1, 1):
                b = a + math.radians(ang) * sgn
                d.line([(bx, by), (bx + math.cos(b) * R * ln, by + math.sin(b) * R * ln)], fill='white', width=int(lw * 0.8))
        tip = S * 2.2
        d.ellipse([c + ux * R - tip, c + uy * R - tip, c + ux * R + tip, c + uy * R + tip], fill='white')
    if variant == 2:  # hexagon plate in the middle
        d.polygon([(c + math.cos(math.radians(k * 60)) * R * 0.22, c + math.sin(math.radians(k * 60)) * R * 0.22) for k in range(6)], fill='white')
    else:
        d.ellipse([c - S * 4, c - S * 4, c + S * 4, c + S * 4], fill='white')
    # soft glow so small flakes stay visible
    glow = img.filter(ImageFilter.GaussianBlur(S * 3))
    out = Image.alpha_composite(glow, img)
    return out.resize((n, n), Image.LANCZOS)

def embed(name, data):
    p = os.path.join(ROOT, 'Source', 'PioneerToolkit', 'Private', 'UI', 'PTIconData.h')
    s = open(p, encoding='utf-8', newline='').read()
    s = re.sub(r'\t// %s \(tools/christmas\.py\)\r?\n.*?\t// end %s\r?\n(\r?\n)?' % (name, name), '', s, flags=re.S)
    s = re.sub(r'\t\tif \(Name == TEXT\("%s"\)\) return [^\n]*\n' % name, '', s)
    rows = [', '.join(str(x) for x in data[i:i + 40]) for i in range(0, len(data), 40)]
    arr = '\t// %s (tools/christmas.py)\n\tstatic const uint8 %s[] = {\n%s\n\t};\n\t// end %s\n' % (name, name, ',\n'.join('\t\t' + r for r in rows), name)
    find = '\t\tif (Name == TEXT("%s")) return TArrayView<const uint8>(%s, sizeof(%s));\n' % (name, name, name)
    nl = '\r\n' if '\r\n' in s else '\n'
    if nl == '\r\n':  # keep the file's line endings
        arr, find = arr.replace('\n', '\r\n'), find.replace('\n', '\r\n')
    assert s.count('\tinline TArrayView<const uint8> Find(') == 1
    s = s.replace('\tinline TArrayView<const uint8> Find(', arr + nl + '\tinline TArrayView<const uint8> Find(', 1)
    s = s.replace('\t\treturn TArrayView<const uint8>();', find + '\t\treturn TArrayView<const uint8>();', 1)
    b = s.encode('utf-8')
    with open(p, 'r+b') as f:  # r+ (the file can be held open on Windows)
        f.write(b); f.truncate(len(b))
    print('%s: %d bytes embedded' % (name, len(data)))

def main():
    out_dir = os.path.join(ROOT, 'Resources', 'Icons')
    for name, img in [('xmas_tree', tree()), ('xmas_snowman', snowman()), ('xmas_icon', icon()), ('xmas_dot', dot()),
                      ('xmas_flake0', flake(0)), ('xmas_flake1', flake(1)), ('xmas_flake2', flake(2))]:
        out = os.path.join(out_dir, name + '.png')
        img.save(out, optimize=True)
        embed(name, open(out, 'rb').read())

if __name__ == '__main__':
    main()
