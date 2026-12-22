"""Icons of the "Machine inspect" lines (efficiency, clock speed, production boost, power): white shapes, tinted by the
window. Small on purpose (36 px, shown at about 18): textures made at runtime have no mips.
-> Resources/Icons/insp_*.png, embedded under the same names.
    python tools/inspect_icons.py
"""
import math, os, sys
from PIL import Image, ImageDraw
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from iris import embed, ROOT

S = 288  # drawn big, scaled down
W = 26
FULL = (255, 255, 255, 255)

def cap(d, x, y, r=W / 2): d.ellipse((x - r, y - r, x + r, y + r), fill=FULL)

def line(d, points):
    d.line(points, fill=FULL, width=W, joint='curve')
    for x, y in (points[0], points[-1]): cap(d, x, y)

def efficiency(d):  # bars going up
    for i, h in enumerate((90, 150, 220)):
        x = 34 + i * 80
        d.rounded_rectangle((x, 254 - h, x + 58, 254), 12, fill=FULL)

def clock(d):  # speedometer
    c, r = (144, 164), 112
    d.arc((c[0] - r, c[1] - r, c[0] + r, c[1] + r), 150, 390, fill=FULL, width=W)
    for a in (150, 390):
        cap(d, c[0] + (r - W / 2) * math.cos(math.radians(a)), c[1] + (r - W / 2) * math.sin(math.radians(a)))
    line(d, [c, (c[0] + 52, c[1] - 58)])
    cap(d, c[0], c[1], 24)

def boost(d):  # double arrow up
    for y in (40, 134): line(d, [(48, y + 100), (144, y + 8), (240, y + 100)])

def power(d):  # lightning bolt
    d.polygon([(172, 16), (56, 164), (132, 164), (112, 272), (232, 118), (154, 118)], fill=FULL)

def main():
    for name, draw in (('insp_efficiency', efficiency), ('insp_clock', clock), ('insp_boost', boost), ('insp_power', power)):
        im = Image.new('RGBA', (S, S), (255, 255, 255, 0))
        draw(ImageDraw.Draw(im))
        alpha = im.split()[3].resize((36, 36), Image.LANCZOS)
        icon = Image.new('RGBA', (36, 36), (255, 255, 255, 0))
        icon.putalpha(alpha)
        out = os.path.join(ROOT, 'Resources', 'Icons', name + '.png')
        icon.save(out, optimize=True)
        embed(name, open(out, 'rb').read())

if __name__ == '__main__':
    main()
