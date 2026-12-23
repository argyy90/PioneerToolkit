"""Sidebar icon of the Skins page: a white t-shirt on a hanger, tinted by the menu.
-> Resources/Icons/skins.png, embedded under the same name.
    python tools/skins_tab.py
"""
import os, sys
from PIL import Image, ImageDraw
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from iris import embed, ROOT

S = 1024  # drawn big, scaled down
SIZE = 64
FULL, NONE = 255, 0

def main():
    a = Image.new('L', (S, S), NONE)
    d = ImageDraw.Draw(a)
    # shirt: shoulders, sleeves, body
    d.polygon([(372, 300), (652, 300), (780, 346), (944, 540), (820, 652), (736, 574), (736, 904), (288, 904), (288, 574), (204, 652), (80, 540), (244, 346)], fill=FULL)
    # neck
    d.ellipse((392, 206, 632, 416), fill=NONE)
    # hanger: hook and the two arms that end in the neck
    d.arc((444, 88, 580, 224), 180, 450, fill=FULL, width=44)
    d.line([(512, 206), (512, 290)], fill=FULL, width=44)
    d.line([(404, 366), (512, 284), (620, 366)], fill=FULL, width=44, joint='curve')
    alpha = a.resize((SIZE, SIZE), Image.LANCZOS)
    icon = Image.new('RGBA', (SIZE, SIZE), (255, 255, 255, 0))
    icon.putalpha(alpha)
    out = os.path.join(ROOT, 'Resources', 'Icons', 'skins.png')
    icon.save(out, optimize=True)
    embed('skins', open(out, 'rb').read())

if __name__ == '__main__':
    main()
