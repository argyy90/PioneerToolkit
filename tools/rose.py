"""Draws the blue rose of the easter egg (own artwork in woodcut style, no source image is traced):
4 layers for the bloom animation + a 64 px logo. Run: python tools/rose.py (writes rose_*.png into the current folder,
copy them to Resources/Icons, then embed them into PTIconData.h)."""
import math, random
from PIL import Image, ImageDraw
S = 2048; C = S / 2
random.seed(11)
INK = (28, 20, 20, 255)          # woodcut black
TEAL = (22, 104, 136, 255)       # petrol blue
TEAL_D = (16, 82, 110, 255)      # a bit darker for inner petals
SQ = 0.86                        # 3/4 view: flatter vertically

def P(r, a, cx=C, cy=C):
    return (cx + r * math.cos(a), cy + r * math.sin(a) * SQ)

def taper(d, pts, w0, w1, fill=INK):
    """tapered brush stroke along a polyline (woodcut cut)"""
    n = len(pts)
    if n < 2: return
    left = []; right = []
    for i, (x, y) in enumerate(pts):
        x0, y0 = pts[max(i - 1, 0)]; x1, y1 = pts[min(i + 1, n - 1)]
        dx, dy = x1 - x0, y1 - y0; L = math.hypot(dx, dy) or 1
        nx, ny = -dy / L, dx / L
        w = (w0 + (w1 - w0) * i / (n - 1)) / 2
        left.append((x + nx * w, y + ny * w)); right.append((x - nx * w, y - ny * w))
    d.polygon(left + right[::-1], fill=fill)

def petal_outline(th, r0, r1, w, wave, n=48):
    pts = []
    def side(t): return w * (0.32 + 0.68 * math.sin(min(1, t * 1.15) * math.pi / 2) ** 0.7)
    for i in range(n + 1):                      # left side going out
        t = i / n; pts.append(P(r0 + (r1 * 0.88 - r0) * t, th - side(t)))
    for i in range(1, n):                       # wavy top edge
        t = i / n; a = th - w + 2 * w * t
        rr = r1 * (0.88 + 0.12 * math.sin(t * math.pi) ** 0.5) + r1 * wave * math.sin(t * math.pi * 2.0 + th * 3)
        pts.append(P(rr, a))
    for i in range(n, -1, -1):                  # right side back in
        t = i / n; pts.append(P(r0 + (r1 * 0.88 - r0) * t, th + side(t)))
    return pts

def petal(d, th, r0, r1, w, fill=TEAL, wave=0.03, cuts=5, curl=True):
    pts = petal_outline(th, r0, r1, w, wave)
    d.polygon(pts, fill=INK)
    k = 0.035 * (r1 - r0) / r1 + 0.02
    inner = [(C + (x - C) * (1 - k) + (P(r0 + (r1 - r0) * .5, th)[0] - C) * k,
              C + (y - C) * (1 - k) + (P(r0 + (r1 - r0) * .5, th)[1] - C) * k) for x, y in pts]
    inner = petal_outline(th, r0 + (r1 - r0) * 0.04, r1 * 0.965, w * 0.9, wave)
    d.polygon(inner, fill=fill)
    # woodcut cuts: black wedges fanning out from the base
    for j in range(cuts):
        f = (j + 0.5) / cuts * 2 - 1
        a0 = th + f * w * 0.45; a1 = th + f * w * 0.75
        ln = 0.18 + 0.12 * random.random() + 0.08 * (1 - abs(f))
        st = 0.42 + 0.06 * random.random()
        pts2 = [P(r0 + (r1 - r0) * (st + ln * t), a0 + (a1 - a0) * t * 0.5) for t in [i / 12 for i in range(13)]]
        taper(d, pts2, S * 0.016, 0)
    # a few thin cuts from the edge inward (texture)
    # side shadow: a long curved cut along one side of the petal
    side = [P(r0 + (r1 * 0.85 - r0) * (0.45 + 0.5 * t), th - w * (0.78 - 0.1 * t)) for t in [i / 16 for i in range(17)]]
    taper(d, side, S * 0.012, 0)
    if curl:  # rolled-back top edge
        band = [P(r1 * (0.80 + 0.06 * math.sin(t * math.pi)), th - w * 0.82 + 1.64 * w * t) for t in [i / 30 for i in range(31)]]
        taper(d, band, S * 0.004, S * 0.010)

def ring(specs):
    im = Image.new('RGBA', (S, S), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    for (n, r0, r1, w, off, fill, wave, front) in specs:
        order = sorted(range(n), key=lambda i: math.sin(off + 2 * math.pi * i / n))  # back petals first
        for i in order:
            th = off + 2 * math.pi * i / n
            big = 1 + front * (math.sin(th) + 1) / 2        # front (bottom) petals a bit larger
            petal(d, th, r0, r1 * big, w, fill, wave)
    return im

def cup(d, cx, cy, r, a0, span, th, fill):
    """one wrapped inner petal: a thick band around the center with a tapering end"""
    outer = []; inner = []
    for i in range(61):
        t = i / 60; a = a0 + span * t
        tp = math.sin(t * math.pi) ** 0.6
        outer.append((cx + r * math.cos(a), cy + r * math.sin(a) * SQ))
        ri = r - th * tp
        inner.append((cx + ri * math.cos(a), cy + ri * math.sin(a) * SQ))
    d.polygon(outer + inner[::-1], fill=INK)
    o2 = []; i2 = []
    for i in range(61):
        t = 0.03 + 0.94 * i / 60; a = a0 + span * t
        tp = math.sin(t * math.pi) ** 0.6
        o2.append((cx + (r - th * 0.10) * math.cos(a), cy + (r - th * 0.10) * math.sin(a) * SQ))
        ri = r - th * tp * 0.80
        i2.append((cx + ri * math.cos(a), cy + ri * math.sin(a) * SQ))
    d.polygon(o2 + i2[::-1], fill=fill)
    # cuts along the band
    # one long cut following the band (curved woodcut line)
    pts = [(cx + (r - th * 0.42) * math.cos(a0 + span * (0.15 + 0.6 * u)), cy + (r - th * 0.42) * math.sin(a0 + span * (0.15 + 0.6 * u)) * SQ) for u in [q / 24 for q in range(25)]]
    taper(d, pts, S * 0.009, 0)

def spiral(ks, R0):
    im = Image.new('RGBA', (S, S), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    cx, cy = C - 20, C - 70                     # the heart sits a little higher (3/4 view)
    for k in ks:
        r = R0 * (0.80 ** k)
        cup(d, cx + 10 * math.cos(k * 2.2), cy + 10 * math.sin(k * 2.2), r, k * 2.15 + 0.3, 3.9, r * 0.45, TEAL if k % 2 == 0 else TEAL_D)
    if ks[-1] >= 9:
        d.ellipse([cx - 22, cy - 18, cx + 22, cy + 18], fill=INK)
    return im

layers = [
    ring([(7, 300, 900, math.radians(30), 0.25, TEAL, 0.035, 0.10)]),
    ring([(6, 260, 720, math.radians(33), 0.70, TEAL, 0.03, 0.08)]),
    spiral([0, 1, 2, 3], 520),
    spiral([4, 5, 6, 7, 8, 9, 10], 520),
]

def fit(l, size):
    return l.resize((size, size), Image.LANCZOS)

full = Image.new('RGBA', (S, S), (0, 0, 0, 0))
for i, l in enumerate(layers):
    fit(l, 512).save(f'rose_l{i}.png', optimize=True)
    full.alpha_composite(l)
fit(full, 64).save('rose_logo.png', optimize=True)
prev = Image.new('RGBA', (512, 512), (35, 25, 25, 255)); prev.alpha_composite(fit(full, 512)); prev.save('preview.png')
# shipped files: 256-color PNGs (much smaller in the DLL)
for n in ['rose_l0', 'rose_l1', 'rose_l2', 'rose_l3', 'rose_logo']:
    Image.open(n + '.png').convert('RGBA').quantize(colors=256, method=Image.Quantize.FASTOCTREE).save(n + '.png', optimize=True)
