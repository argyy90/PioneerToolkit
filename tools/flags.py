"""Draws the language flags (simple versions) into Resources/Flags/flag_<code>.png and embeds them into
Source/PioneerToolkit/Private/UI/PTIconData.h (replacing older flag_ entries).  python tools/flags.py"""
import io, math, os, re
from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W, H, S = 60, 40, 4  # size, drawn 4x bigger and scaled down (smooth edges)

def star(d, cx, cy, r, color, rot=-90):
    pts = []
    for i in range(10):
        a = math.radians(rot + i * 36)
        rr = r if i % 2 == 0 else r * 0.4
        pts.append((cx + rr * math.cos(a), cy + rr * math.sin(a)))
    d.polygon(pts, fill=color)

def stripes(d, colors, vertical=False):
    n = len(colors)
    for i, c in enumerate(colors):
        if vertical:
            d.rectangle([i * W * S / n, 0, (i + 1) * W * S / n, H * S], fill=c)
        else:
            d.rectangle([0, i * H * S / n, W * S, (i + 1) * H * S / n], fill=c)

def flag(code):
    img = Image.new('RGBA', (W * S, H * S), (255, 255, 255, 255))
    d = ImageDraw.Draw(img)
    w, h = W * S, H * S
    if code == 'en':  # United States
        for i in range(13):
            d.rectangle([0, i * h / 13, w, (i + 1) * h / 13], fill=(178, 34, 52) if i % 2 == 0 else (255, 255, 255))
        cw, ch = w * 0.4, h * 7 / 13
        d.rectangle([0, 0, cw, ch], fill=(60, 59, 110))
        for row in range(5):
            for col in range(6):
                star(d, cw * (col + 0.5) / 6, ch * (row + 0.5) / 5, h * 0.035, 'white')
    elif code == 'de': stripes(d, [(0, 0, 0), (221, 0, 0), (255, 206, 0)])
    elif code == 'fr': stripes(d, [(0, 35, 149), (255, 255, 255), (237, 41, 57)], True)
    elif code == 'it': stripes(d, [(0, 146, 70), (255, 255, 255), (206, 43, 55)], True)
    elif code == 'ru': stripes(d, [(255, 255, 255), (0, 57, 166), (213, 43, 30)])
    elif code == 'uk': stripes(d, [(0, 87, 183), (255, 215, 0)])
    elif code == 'pl': stripes(d, [(255, 255, 255), (220, 20, 60)])
    elif code == 'es':
        d.rectangle([0, 0, w, h], fill=(170, 21, 27)); d.rectangle([0, h / 4, w, h * 3 / 4], fill=(241, 191, 0))
    elif code == 'tr':
        d.rectangle([0, 0, w, h], fill=(227, 10, 23))
        d.ellipse([w * 0.2, h * 0.25, w * 0.2 + h * 0.5, h * 0.75], fill='white')
        d.ellipse([w * 0.26, h * 0.3, w * 0.26 + h * 0.4, h * 0.7], fill=(227, 10, 23))
        star(d, w * 0.58, h / 2, h * 0.13, 'white', rot=180)
    elif code == 'ja':
        d.ellipse([w / 2 - h * 0.3, h * 0.2, w / 2 + h * 0.3, h * 0.8], fill=(188, 0, 45))
    elif code == 'ko':
        cx, cy, r = w / 2, h / 2, h * 0.25
        d.pieslice([cx - r, cy - r, cx + r, cy + r], 180, 360, fill=(205, 46, 58)); d.pieslice([cx - r, cy - r, cx + r, cy + r], 0, 180, fill=(0, 71, 160))
        d.ellipse([cx - r, cy - r / 2, cx, cy + r / 2], fill=(205, 46, 58)); d.ellipse([cx, cy - r / 2, cx + r, cy + r / 2], fill=(0, 71, 160))
        for (x, y, a) in [(0.17, 0.2, 33), (0.83, 0.8, 33), (0.83, 0.2, -33), (0.17, 0.8, -33)]:
            bar = Image.new('RGBA', (int(h * 0.22), int(h * 0.18)), (0, 0, 0, 0)); bd = ImageDraw.Draw(bar)
            for k in range(3): bd.rectangle([0, k * h * 0.07, h * 0.22, k * h * 0.07 + h * 0.04], fill='black')
            bar = bar.rotate(a, expand=True); img.alpha_composite(bar, (int(w * x - bar.width / 2), int(h * y - bar.height / 2)))
    elif code in ('zh-Hans', 'zh-Hant'):
        if code == 'zh-Hans':  # China
            d.rectangle([0, 0, w, h], fill=(222, 41, 16))
            star(d, w * 0.17, h * 0.25, h * 0.15, (255, 222, 0))
            for (x, y) in [(0.33, 0.1), (0.4, 0.2), (0.4, 0.35), (0.33, 0.45)]:
                star(d, w * x, h * y, h * 0.05, (255, 222, 0))
        else:  # Taiwan
            d.rectangle([0, 0, w, h], fill=(254, 0, 0)); d.rectangle([0, 0, w / 2, h / 2], fill=(0, 0, 149))
            star(d, w / 4, h / 4, h * 0.15, 'white')
    elif code == 'pt-BR':
        d.rectangle([0, 0, w, h], fill=(0, 151, 57))
        d.polygon([(w * 0.08, h / 2), (w / 2, h * 0.1), (w * 0.92, h / 2), (w / 2, h * 0.9)], fill=(254, 221, 0))
        d.ellipse([w / 2 - h * 0.22, h / 2 - h * 0.22, w / 2 + h * 0.22, h / 2 + h * 0.22], fill=(0, 39, 118))
    img = img.resize((W, H), Image.LANCZOS)
    # thin dark frame so white flags stay visible on the light hover
    ImageDraw.Draw(img).rectangle([0, 0, W - 1, H - 1], outline=(0, 0, 0, 90))
    return img

CODES = ['en', 'de', 'fr', 'es', 'pt-BR', 'ru', 'pl', 'zh-Hans', 'ja', 'ko', 'it', 'uk', 'zh-Hant', 'tr']

def main():
    out_dir = os.path.join(ROOT, 'Resources', 'Flags'); os.makedirs(out_dir, exist_ok=True)
    blobs = {}
    for c in CODES:
        img = flag(c); img.save(os.path.join(out_dir, 'flag_%s.png' % c))
        b = io.BytesIO(); img.save(b, 'PNG'); blobs['flag_' + c] = b.getvalue()
    p = os.path.join(ROOT, 'Source', 'PioneerToolkit', 'Private', 'UI', 'PTIconData.h')
    s = open(p, encoding='utf-8').read()
    s = re.sub(r'\t// flags \(tools/flags\.py\)\n.*?\t// end flags\n', '', s, flags=re.S)
    s = re.sub(r'\t\tif \(Name == TEXT\("flag_[^"]*"\)\) return [^\n]*\n', '', s)
    arrays, finds = ['\t// flags (tools/flags.py)\n'], ''
    for name, data in blobs.items():
        ident = name.replace('-', '_')
        rows = [', '.join(str(x) for x in data[i:i + 40]) for i in range(0, len(data), 40)]
        arrays.append('\tstatic const uint8 %s[] = {\n%s\n\t};\n' % (ident, ',\n'.join('\t\t' + r for r in rows)))
        finds += '\t\tif (Name == TEXT("%s")) return TArrayView<const uint8>(%s, sizeof(%s));\n' % (name, ident, ident)
    arrays.append('\t// end flags\n')
    s = s.replace('\tinline TArrayView<const uint8> Find(', ''.join(arrays) + '\n\tinline TArrayView<const uint8> Find(', 1)
    s = s.replace('\t\treturn TArrayView<const uint8>();', finds + '\t\treturn TArrayView<const uint8>();', 1)
    open(p, 'w', encoding='utf-8', newline='').write(s)
    print('%d flags embedded' % len(blobs))

if __name__ == '__main__':
    main()
