"""Draws the blue rose of the easter egg: own drawing in woodcut style (petal shapes are designed here by hand,
nothing traced). 4 layers for the bloom animation + 64 px logo.
Run: python tools/rose.py -> rose_*.png (copy to Resources/Icons, embed into PTIconData.h)."""
import math, random
from PIL import Image, ImageDraw, ImageChops
random.seed(5)
K = 4; S = 512 * K
INK = (30, 22, 22, 255)
TEAL = (21, 103, 135, 255)
LINE = 5.5  # outline width in 512 space

def smooth(pts, it=3):
    """Chaikin smoothing; a point given as (x, y, 's') stays a sharp corner"""
    P = [(p[0], p[1], len(p) > 2) for p in pts]
    for _ in range(it):
        Q = []
        n = len(P)
        for i in range(n):
            a = P[i]; b = P[(i + 1) % n]
            if a[2]: Q.append(a)
            else:
                Q.append((a[0] * 0.75 + b[0] * 0.25, a[1] * 0.75 + b[1] * 0.25, False)) if False else None
            Q.append((a[0] * 0.75 + b[0] * 0.25, a[1] * 0.75 + b[1] * 0.25, False))
            Q.append((a[0] * 0.25 + b[0] * 0.75, a[1] * 0.25 + b[1] * 0.75, False))
        P = Q
    return [((256 + (x - 256) * ZOOM) * K, (262 + (y - 262) * ZOOM) * K) for x, y, _ in P]

ZOOM = 1.22
def Z(p): return (256 + (p[0] - 256) * ZOOM, 262 + (p[1] - 262) * ZOOM)

def arc(cx, cy, rx, ry, a0, a1, n=10):
    return [(cx + rx * math.cos(math.radians(a0 + (a1 - a0) * i / (n - 1))), cy + ry * math.sin(math.radians(a0 + (a1 - a0) * i / (n - 1)))) for i in range(n)]

def taper(d, pts, w0, w1):
    n = len(pts); L, R = [], []
    for i, (x, y) in enumerate(pts):
        x0, y0 = pts[max(i - 1, 0)]; x1, y1 = pts[min(i + 1, n - 1)]
        dx, dy = x1 - x0, y1 - y0; l = math.hypot(dx, dy) or 1
        nx, ny = -dy / l, dx / l; w = (w0 + (w1 - w0) * i / (n - 1)) / 2
        L.append((x + nx * w, y + ny * w)); R.append((x - nx * w, y - ny * w))
    d.polygon(L + R[::-1], fill=INK)

def curve(a, b, bend, n=16):
    """points from a to b, bent sideways by 'bend' (512 units)"""
    (ax, ay), (bx, by) = Z(a), Z(b)
    dx, dy = bx - ax, by - ay; l = math.hypot(dx, dy) or 1
    nx, ny = -dy / l, dx / l
    return [((ax + dx * t + nx * bend * math.sin(t * math.pi)) * K, (ay + dy * t + ny * bend * math.sin(t * math.pi)) * K) for t in [i / (n - 1) for i in range(n)]]

def petal(img, outline, base, cuts=7, spread=50, reach=(0.35, 0.6), rim=None, extra=()):
    """outline: corner points; base: where the petal comes from (cuts start there, clipped to the petal)"""
    poly = smooth(outline)
    mask = Image.new('L', (S, S), 0); ImageDraw.Draw(mask).polygon(poly, fill=255)
    layer = Image.new('RGBA', (S, S), (0, 0, 0, 0)); d = ImageDraw.Draw(layer)
    d.polygon(poly, fill=TEAL)
    # woodcut cuts fanning out from the base
    cx = sum(p[0] for p in outline) / len(outline); cy = sum(p[1] for p in outline) / len(outline)
    ang = math.atan2(cy - base[1], cx - base[0]); dist = math.hypot(cx - base[0], cy - base[1])
    for j in range(cuts):
        f = (j + 0.5) / cuts * 2 - 1
        a = ang + math.radians(spread) * f * 0.5 + random.uniform(-0.04, 0.04)
        ln = dist * random.uniform(*reach) * (1.25 - 0.4 * abs(f)) + dist * 0.6
        end = (base[0] + math.cos(a) * ln, base[1] + math.sin(a) * ln)
        taper(d, curve(base, end, random.uniform(-6, 6)), (9 + 5 * (1 - abs(f))) * K, 0)
    for (a, b, bend, w) in extra:   # hand-placed lines (folds, rolled edges)
        taper(d, curve(a, b, bend), w * K, 0.6 * K)
    if rim:                          # rolled-back edge: a line just inside the outline, thick in the middle
        a, b, bend = rim
        pts = curve(a, b, bend, 24)
        n = len(pts)
        for i in range(n - 1):
            w = (1.5 + 4.5 * math.sin(i / (n - 1) * math.pi)) * K
            taper(d, pts[i:i + 2], w, w)
    clip = Image.new('RGBA', (S, S), (0, 0, 0, 0)); clip.paste(layer, (0, 0), mask)
    img.alpha_composite(clip)
    ImageDraw.Draw(img).line(poly + [poly[0]], fill=INK, width=int(LINE * K), joint='curve')

def spiral_heart(img, cx, cy, R):
    d = ImageDraw.Draw(img)
    # dark heart, then wrapped bands
    d.ellipse([(cx - R) * K, (cy - R * 0.78) * K, (cx + R) * K, (cy + R * 0.78) * K], fill=INK)
    for k in range(6):
        r = R * (0.92 ** 0) * (0.78 ** k)
        a0 = k * 2.25 + 0.6; span = 4.1 - k * 0.15
        th = r * 0.55
        outer, inner = [], []
        for i in range(41):
            t = i / 40; a = a0 + span * t; tp = math.sin(t * math.pi) ** 0.55
            ox = cx + r * math.cos(a); oy = cy + r * math.sin(a) * 0.78 - k * 1.5
            ri = r - th * tp
            ix = cx + ri * math.cos(a) + 2; iy = cy + ri * math.sin(a) * 0.78 - k * 1.5 + 1
            outer.append((ox * K, oy * K)); inner.append((ix * K, iy * K))
        d.polygon(outer + inner[::-1], fill=TEAL)
        d.line(outer, fill=INK, width=int(3 * K), joint='curve')
        # cut inside the band
        mid = [((outer[i][0] * 0.55 + inner[i][0] * 0.45), (outer[i][1] * 0.55 + inner[i][1] * 0.45)) for i in range(8, 30)]
        taper(d, mid, 4 * K, 0.5 * K)

def new(): return Image.new('RGBA', (S, S), (0, 0, 0, 0))
CX, CY = 262, 218   # heart of the rose (seen a bit from above: heart in the upper half)

# ---- layer 0: outer petals (back and sides), irregular, angular, rolled tips
L0 = new()
petal(L0, [(196,150),(214,112,'s'),(244,128),(268,104,'s'),(300,118),(330,112,'s'),(338,150),(300,170),(240,172)], (CX, CY), cuts=9, spread=80,
      rim=((210,124),(326,124),-8))
petal(L0, [(150,176),(118,160,'s'),(130,200),(104,250,'s'),(130,282),(176,270),(206,226),(196,184)], (CX, CY), cuts=8, spread=70,
      rim=((122,170),(112,246),10))
petal(L0, [(330,160),(366,140,'s'),(372,178),(408,214,'s'),(392,256),(352,272),(320,236),(318,190)], (CX, CY), cuts=8, spread=70,
      rim=((364,150),(398,222),-10))
petal(L0, [(122,272),(110,316,'s'),(150,352),(196,372,'s'),(232,352),(222,304),(170,286)], (CX, CY), cuts=8, spread=60,
      rim=((116,306),(188,364),-8))
petal(L0, [(398,252),(404,300,'s'),(370,338),(324,362,'s'),(292,344),(304,300),(352,278)], (CX, CY), cuts=8, spread=60,
      rim=((402,292),(332,352),10))
petal(L0, [(212,340),(236,396,'s'),(262,384),(292,402,'s'),(318,350),(296,320),(236,322)], (CX, CY), cuts=8, spread=50,
      rim=((240,388),(290,394),-6))

# ---- layer 1: middle petals, cupped around the heart
L1 = new()
# left: wraps the heart from the left, outer edge bulges out
petal(L1, [(196,160,'s')] + arc(206,222,62,66,250,130,9) + [(190,292,'s'),(214,262),(224,226),(218,190)], (CX, CY), cuts=8, spread=70,
      rim=((178,180),(160,250),10))
petal(L1, [(320,154,'s'),(336,170)] + arc(316,218,62,64,-70,55,9) + [(336,288,'s'),(312,262),(300,224),(304,186)], (CX, CY), cuts=8, spread=70,
      rim=((350,176),(366,244),-10))
# front bowl: top edge is a "smile" under the heart, bottom edge a deeper curve
petal(L1, [(156,258,'s')] + arc(260,252,102,36,172,8,12) + [(364,250,'s'),(356,296)] + arc(262,290,96,78,12,88,7) + [(262,372,'s')] + arc(262,290,96,78,92,168,7) + [(166,300)],
      (CX, CY - 10), cuts=14, spread=125, reach=(0.4, 0.7), rim=((172,284),(348,280),26),
      extra=[((210,300),(236,352),6,6), ((316,296),(290,352),-6,6)])

# ---- layer 2: inner cup (the bowl right around the heart)
L2 = new()
petal(L2, [(204,214,'s')] + arc(264,206,62,58,188,232,4) + [(226,154,'s'),(250,150)] + arc(264,206,60,64,258,282,3) + [(286,142,'s'),(304,158)] + arc(264,206,62,58,312,352,4) + [(326,214,'s')] + arc(264,214,60,34,10,170,10),
      (CX, CY + 30), cuts=11, spread=120, reach=(0.25, 0.4), rim=((216,168),(314,170),-12))
petal(L2, [(202,226,'s')] + arc(264,214,62,30,170,10,10) + [(328,222,'s'),(320,252)] + arc(264,246,58,32,10,170,10) + [(206,254)], (CX, CY - 20), cuts=10, spread=110,
      reach=(0.3, 0.5), rim=((214,240),(314,240),10))

# ---- layer 3: the spiral heart
L3 = new()
hx, hy = Z((CX, CY - 12)); spiral_heart(L3, hx, hy, 46 * ZOOM)

layers = [L0, L1, L2, L3]
def fit(l, size): return l.resize((size, size), Image.LANCZOS)
full = new()
for i, l in enumerate(layers):
    fit(l, 512).save(f'rose_l{i}.png', optimize=True); full.alpha_composite(l)
fit(full, 64).save('rose_logo.png', optimize=True)
prev = Image.new('RGBA', (512, 512), (35, 25, 25, 255)); prev.alpha_composite(fit(full, 512)); prev.save('preview.png')
for n in ['rose_l0', 'rose_l1', 'rose_l2', 'rose_l3', 'rose_logo']:
    Image.open(n + '.png').convert('RGBA').quantize(colors=256, method=Image.Quantize.FASTOCTREE).save(n + '.png', optimize=True)
